#include "philatelist/template.h"

#include "templates_builtin.h"

#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include <glib/gstdio.h>

typedef enum {
  PHILATELIST_TEMPLATE_VALUE_STRING,
  PHILATELIST_TEMPLATE_VALUE_SAFE_STRING,
  PHILATELIST_TEMPLATE_VALUE_BOOL,
  PHILATELIST_TEMPLATE_VALUE_INT64,
  PHILATELIST_TEMPLATE_VALUE_OBJECT,
  PHILATELIST_TEMPLATE_VALUE_LIST
} PhilatelistTemplateValueType;

struct _PhilatelistTemplateValue {
  PhilatelistTemplateValueType type;
  union {
    gchar *string_value;
    gboolean bool_value;
    gint64 int64_value;
    GHashTable *object_value;  /* key=gchar*, value=PhilatelistTemplateValue* */
    GPtrArray *list_value;     /* 元素为 PhilatelistTemplateValue* */
  } data;
};

typedef enum {
  TEMPLATE_NODE_TEXT,
  TEMPLATE_NODE_OUTPUT,
  TEMPLATE_NODE_IF,
  TEMPLATE_NODE_FOR,
  TEMPLATE_NODE_INCLUDE
} TemplateNodeType;

typedef struct TemplateNode TemplateNode;
typedef struct CompiledTemplate CompiledTemplate;
typedef struct RenderCacheEntry RenderCacheEntry;
typedef struct RenderContext RenderContext;

struct TemplateNode {
  TemplateNodeType type;
  gchar *text;
  gchar *expr;
  gchar *loop_var;
  gchar *iter_expr;
  gboolean raw_output;
  GPtrArray *children;
};

struct CompiledTemplate {
  gchar *logical_name;
  gchar *origin_id;
  guint64 signature;
  gboolean uses_includes;
  GPtrArray *nodes;
};

struct RenderCacheEntry {
  gchar *output;
  gint64 expires_at;
};

typedef struct {
  gchar *logical_name;
  gchar *origin_id;
  gchar *content;
  guint64 signature;
} TemplateSource;

struct RenderContext {
  const PhilatelistTemplateValue *root;
  GPtrArray *locals;
  PhilatelistTemplateEscapeMode escape_mode;
  guint include_depth;
};

struct _PhilatelistTemplateEngine {
  PhilatelistTemplateConfig config;
  GHashTable *compiled_cache;
  GHashTable *render_cache;
  GQueue *render_cache_order;
  GMutex lock;
};

typedef struct {
  gchar *name;
  const PhilatelistTemplateValue *value;
} LocalBinding;

static void template_node_free(TemplateNode *node);
static void compiled_template_free(CompiledTemplate *compiled);
static void render_cache_entry_free(RenderCacheEntry *entry);
static void local_binding_free(LocalBinding *binding);
static gboolean nodes_use_includes(const GPtrArray *nodes);
static gboolean render_nodes(PhilatelistTemplateEngine *engine,
                             const GPtrArray *nodes,
                             RenderContext *context,
                             GString *out,
                             GError **error);
static CompiledTemplate *template_engine_load_compiled(PhilatelistTemplateEngine *engine,
                                                       const gchar *template_name,
                                                       gboolean *owned,
                                                       GError **error);
static gchar *template_engine_render_internal(PhilatelistTemplateEngine *engine,
                                              const gchar *template_name,
                                              const PhilatelistTemplateValue *context_value,
                                              const gchar *cache_key,
                                              PhilatelistTemplateEscapeMode escape_mode,
                                              guint include_depth,
                                              GError **error);

static void
template_source_clear(TemplateSource *source)
{
  if (source == NULL) {
    return;
  }

  g_free(source->logical_name);
  g_free(source->origin_id);
  g_free(source->content);
}

static TemplateNode *
template_node_new(TemplateNodeType type)
{
  TemplateNode *node = g_new0(TemplateNode, 1);
  node->type = type;
  return node;
}

static void
template_node_free(TemplateNode *node)
{
  if (node == NULL) {
    return;
  }

  g_free(node->text);
  g_free(node->expr);
  g_free(node->loop_var);
  g_free(node->iter_expr);
  g_clear_pointer(&node->children, g_ptr_array_unref);
  g_free(node);
}

static void
compiled_template_free(CompiledTemplate *compiled)
{
  if (compiled == NULL) {
    return;
  }

  g_free(compiled->logical_name);
  g_free(compiled->origin_id);
  g_clear_pointer(&compiled->nodes, g_ptr_array_unref);
  g_free(compiled);
}

static void
render_cache_entry_free(RenderCacheEntry *entry)
{
  if (entry == NULL) {
    return;
  }

  g_free(entry->output);
  g_free(entry);
}

static void
local_binding_free(LocalBinding *binding)
{
  if (binding == NULL) {
    return;
  }

  g_free(binding->name);
  g_free(binding);
}

static gboolean
nodes_use_includes(const GPtrArray *nodes)
{
  for (guint i = 0; i < nodes->len; i++) {
    TemplateNode *node = g_ptr_array_index((GPtrArray *) nodes, i);

    if (node->type == TEMPLATE_NODE_INCLUDE) {
      return TRUE;
    }

    if (node->children != NULL && nodes_use_includes(node->children)) {
      return TRUE;
    }
  }

  return FALSE;
}

static gboolean
template_name_is_valid(const gchar *template_name)
{
  gchar **parts = NULL;
  gboolean valid = TRUE;

  if (template_name == NULL || template_name[0] == '\0' ||
      g_path_is_absolute(template_name) || strchr(template_name, '\\') != NULL) {
    return FALSE;
  }

  parts = g_strsplit(template_name, "/", -1);
  for (guint i = 0; parts[i] != NULL; i++) {
    if (parts[i][0] == '\0' || g_strcmp0(parts[i], ".") == 0 || g_strcmp0(parts[i], "..") == 0) {
      valid = FALSE;
      break;
    }
  }

  g_strfreev(parts);
  return valid;
}

static gboolean
path_is_within_base(const gchar *base,
                    const gchar *candidate)
{
  gsize base_len = strlen(base);

  if (!g_str_has_prefix(candidate, base)) {
    return FALSE;
  }

  return candidate[base_len] == '\0' || candidate[base_len] == G_DIR_SEPARATOR;
}

static gboolean
try_load_file_template(const gchar *base_dir,
                       const gchar *logical_name,
                       TemplateSource *source)
{
  gchar *real_base = NULL;
  gchar *candidate = NULL;
  gchar *real_candidate = NULL;
  struct stat st = { 0 };
  gboolean loaded = FALSE;

  if (base_dir == NULL || logical_name == NULL) {
    return FALSE;
  }

  real_base = realpath(base_dir, NULL);
  if (real_base == NULL) {
    return FALSE;
  }

  candidate = g_build_filename(base_dir, logical_name, NULL);
  if (g_stat(candidate, &st) != 0 || !S_ISREG(st.st_mode)) {
    goto cleanup;
  }

  real_candidate = realpath(candidate, NULL);
  if (real_candidate == NULL || !path_is_within_base(real_base, real_candidate)) {
    goto cleanup;
  }

  if (!g_file_get_contents(real_candidate, &source->content, NULL, NULL)) {
    goto cleanup;
  }

  source->logical_name = g_strdup(logical_name);
  source->origin_id = g_strdup(real_candidate);
  source->signature = (((guint64) st.st_mtime) << 32) ^ (guint64) st.st_size;
  loaded = TRUE;

cleanup:
  free(real_base);
  g_free(candidate);
  free(real_candidate);
  return loaded;
}

static gboolean
load_embedded_template(const gchar *logical_name,
                       TemplateSource *source)
{
  const PhilatelistBuiltinTemplate *builtin = philatelist_template_builtin_lookup(logical_name);

  if (builtin == NULL) {
    return FALSE;
  }

  source->logical_name = g_strdup(logical_name);
  source->origin_id = g_strdup_printf("embedded:%s", logical_name);
  source->content = g_strdup(builtin->content);
  source->signature = builtin->signature ^ (guint64) builtin->size;
  return TRUE;
}

static gboolean
template_source_load(PhilatelistTemplateEngine *engine,
                     const gchar *logical_name,
                     TemplateSource *source,
                     GError **error)
{
  if (!template_name_is_valid(logical_name)) {
    g_set_error(error,
                PHILATELIST_TEMPLATE_ERROR,
                PHILATELIST_TEMPLATE_ERROR_INVALID_NAME,
                "invalid template logical name: %s",
                logical_name != NULL ? logical_name : "(null)");
    return FALSE;
  }

  memset(source, 0, sizeof(*source));

  if (try_load_file_template(engine->config.user_override_dir, logical_name, source)) {
    return TRUE;
  }

  if (engine->config.prefer_embedded && load_embedded_template(logical_name, source)) {
    return TRUE;
  }

  for (guint i = 0; i < engine->config.system_dirs->len; i++) {
    const gchar *dir = g_ptr_array_index(engine->config.system_dirs, i);

    if (try_load_file_template(dir, logical_name, source)) {
      return TRUE;
    }
  }

  if (load_embedded_template(logical_name, source)) {
    return TRUE;
  }

  g_set_error(error,
              PHILATELIST_TEMPLATE_ERROR,
              PHILATELIST_TEMPLATE_ERROR_NOT_FOUND,
              "template not found: %s",
              logical_name);
  return FALSE;
}

static gchar *
trim_copy(const gchar *start,
          gsize length)
{
  gchar *copy = g_strndup(start, length);
  g_strstrip(copy);
  return copy;
}

static gsize
find_next_marker(const gchar *input,
                 gsize start,
                 const gchar **marker_out)
{
  const gchar *markers[] = { "[[", "[%", "[#", NULL };
  gsize best = G_MAXSIZE;
  const gchar *best_marker = NULL;

  for (guint i = 0; markers[i] != NULL; i++) {
    const gchar *match = g_strstr_len(input + start, -1, markers[i]);

    if (match != NULL) {
      gsize offset = (gsize) (match - input);
      if (offset < best) {
        best = offset;
        best_marker = markers[i];
      }
    }
  }

  if (marker_out != NULL) {
    *marker_out = best_marker;
  }

  return best;
}

static gboolean
parse_nodes(const gchar *input,
            gsize *position,
            const gchar *end_tag,
            GPtrArray **nodes_out,
            GError **error)
{
  GPtrArray *nodes = g_ptr_array_new_with_free_func((GDestroyNotify) template_node_free);
  gsize length = strlen(input);

  while (*position < length) {
    const gchar *marker = NULL;
    gsize marker_pos = find_next_marker(input, *position, &marker);

    if (marker_pos == G_MAXSIZE) {
      if (*position < length) {
        TemplateNode *text_node = template_node_new(TEMPLATE_NODE_TEXT);
        text_node->text = g_strndup(input + *position, length - *position);
        g_ptr_array_add(nodes, text_node);
      }
      *position = length;
      break;
    }

    if (marker_pos > *position) {
      TemplateNode *text_node = template_node_new(TEMPLATE_NODE_TEXT);
      text_node->text = g_strndup(input + *position, marker_pos - *position);
      g_ptr_array_add(nodes, text_node);
    }

    if (g_strcmp0(marker, "[#") == 0) {
      const gchar *end = g_strstr_len(input + marker_pos, -1, "#]");
      if (end == NULL) {
        g_set_error(error,
                    PHILATELIST_TEMPLATE_ERROR,
                    PHILATELIST_TEMPLATE_ERROR_PARSE,
                    "unterminated template comment");
        g_ptr_array_unref(nodes);
        return FALSE;
      }
      *position = (gsize) (end - input) + 2;
      continue;
    }

    if (g_strcmp0(marker, "[[") == 0) {
      const gchar *end = g_strstr_len(input + marker_pos, -1, "]]");
      TemplateNode *node = NULL;
      gchar *expr = NULL;

      if (end == NULL) {
        g_set_error(error,
                    PHILATELIST_TEMPLATE_ERROR,
                    PHILATELIST_TEMPLATE_ERROR_PARSE,
                    "unterminated template output");
        g_ptr_array_unref(nodes);
        return FALSE;
      }

      expr = trim_copy(input + marker_pos + 2, (gsize) (end - input) - marker_pos - 2);
      node = template_node_new(TEMPLATE_NODE_OUTPUT);
      if (expr[0] == '!') {
        node->raw_output = TRUE;
        g_strstrip(expr + 1);
        node->expr = g_strdup(expr + 1);
        g_free(expr);
      } else {
        node->expr = expr;
      }
      g_ptr_array_add(nodes, node);
      *position = (gsize) (end - input) + 2;
      continue;
    }

    if (g_strcmp0(marker, "[%") == 0) {
      const gchar *end = g_strstr_len(input + marker_pos, -1, "%]");
      gchar *tag = NULL;

      if (end == NULL) {
        g_set_error(error,
                    PHILATELIST_TEMPLATE_ERROR,
                    PHILATELIST_TEMPLATE_ERROR_PARSE,
                    "unterminated template block");
        g_ptr_array_unref(nodes);
        return FALSE;
      }

      tag = trim_copy(input + marker_pos + 2, (gsize) (end - input) - marker_pos - 2);
      *position = (gsize) (end - input) + 2;

      if (end_tag != NULL && g_strcmp0(tag, end_tag) == 0) {
        g_free(tag);
        *nodes_out = nodes;
        return TRUE;
      }

      if (g_str_has_prefix(tag, "if ")) {
        TemplateNode *node = template_node_new(TEMPLATE_NODE_IF);
        node->expr = g_strdup(tag + 3);
        if (!parse_nodes(input, position, "endif", &node->children, error)) {
          g_free(tag);
          template_node_free(node);
          g_ptr_array_unref(nodes);
          return FALSE;
        }
        g_ptr_array_add(nodes, node);
        g_free(tag);
        continue;
      }

      if (g_str_has_prefix(tag, "for ")) {
        TemplateNode *node = template_node_new(TEMPLATE_NODE_FOR);
        gchar **parts = g_strsplit(tag + 4, " in ", 2);

        if (parts[0] == NULL || parts[1] == NULL) {
          g_set_error(error,
                      PHILATELIST_TEMPLATE_ERROR,
                      PHILATELIST_TEMPLATE_ERROR_PARSE,
                      "invalid for block: %s",
                      tag);
          g_strfreev(parts);
          g_free(tag);
          template_node_free(node);
          g_ptr_array_unref(nodes);
          return FALSE;
        }

        node->loop_var = g_strdup(g_strstrip(parts[0]));
        node->iter_expr = g_strdup(g_strstrip(parts[1]));
        g_strfreev(parts);

        if (!parse_nodes(input, position, "endfor", &node->children, error)) {
          g_free(tag);
          template_node_free(node);
          g_ptr_array_unref(nodes);
          return FALSE;
        }

        g_ptr_array_add(nodes, node);
        g_free(tag);
        continue;
      }

      if (g_str_has_prefix(tag, "include ")) {
        TemplateNode *node = template_node_new(TEMPLATE_NODE_INCLUDE);
        gchar *name = trim_copy(tag + 8, strlen(tag + 8));
        gsize len = strlen(name);

        if (len < 2 || name[0] != '"' || name[len - 1] != '"') {
          g_set_error(error,
                      PHILATELIST_TEMPLATE_ERROR,
                      PHILATELIST_TEMPLATE_ERROR_PARSE,
                      "invalid include block: %s",
                      tag);
          g_free(name);
          g_free(tag);
          template_node_free(node);
          g_ptr_array_unref(nodes);
          return FALSE;
        }

        name[len - 1] = '\0';
        node->expr = g_strdup(name + 1);
        g_free(name);
        g_ptr_array_add(nodes, node);
        g_free(tag);
        continue;
      }

      g_set_error(error,
                  PHILATELIST_TEMPLATE_ERROR,
                  PHILATELIST_TEMPLATE_ERROR_PARSE,
                  "unknown template block: %s",
                  tag);
      g_free(tag);
      g_ptr_array_unref(nodes);
      return FALSE;
    }
  }

  if (end_tag != NULL) {
    g_set_error(error,
                PHILATELIST_TEMPLATE_ERROR,
                PHILATELIST_TEMPLATE_ERROR_PARSE,
                "missing closing block tag: %s",
                end_tag);
    g_ptr_array_unref(nodes);
    return FALSE;
  }

  *nodes_out = nodes;
  return TRUE;
}

static CompiledTemplate *
compiled_template_from_source(const TemplateSource *source,
                              GError **error)
{
  CompiledTemplate *compiled = g_new0(CompiledTemplate, 1);
  gsize position = 0;

  compiled->logical_name = g_strdup(source->logical_name);
  compiled->origin_id = g_strdup(source->origin_id);
  compiled->signature = source->signature;

  if (!parse_nodes(source->content, &position, NULL, &compiled->nodes, error)) {
    compiled_template_free(compiled);
    return NULL;
  }

  compiled->uses_includes = nodes_use_includes(compiled->nodes);

  return compiled;
}

static const PhilatelistTemplateValue *
resolve_path(const PhilatelistTemplateValue *root,
             const GPtrArray *locals,
             const gchar *expr)
{
  const PhilatelistTemplateValue *current = NULL;
  gchar **parts = g_strsplit(expr, ".", -1);

  for (gint i = (gint) locals->len - 1; i >= 0; i--) {
    LocalBinding *binding = g_ptr_array_index(locals, (guint) i);
    if (g_strcmp0(binding->name, parts[0]) == 0) {
      current = binding->value;
      break;
    }
  }

  if (current == NULL && root != NULL && root->type == PHILATELIST_TEMPLATE_VALUE_OBJECT) {
    current = g_hash_table_lookup(root->data.object_value, parts[0]);
  }

  for (guint i = 1; parts[i] != NULL && current != NULL; i++) {
    if (current->type != PHILATELIST_TEMPLATE_VALUE_OBJECT) {
      current = NULL;
      break;
    }
    current = g_hash_table_lookup(current->data.object_value, parts[i]);
  }

  g_strfreev(parts);
  return current;
}

static gboolean
value_truthy(const PhilatelistTemplateValue *value)
{
  if (value == NULL) {
    return FALSE;
  }

  switch (value->type) {
    case PHILATELIST_TEMPLATE_VALUE_STRING:
    case PHILATELIST_TEMPLATE_VALUE_SAFE_STRING:
      return value->data.string_value != NULL && value->data.string_value[0] != '\0';
    case PHILATELIST_TEMPLATE_VALUE_BOOL:
      return value->data.bool_value;
    case PHILATELIST_TEMPLATE_VALUE_INT64:
      return value->data.int64_value != 0;
    case PHILATELIST_TEMPLATE_VALUE_OBJECT:
      return g_hash_table_size(value->data.object_value) > 0;
    case PHILATELIST_TEMPLATE_VALUE_LIST:
      return value->data.list_value->len > 0;
    default:
      return FALSE;
  }
}

static gchar *
value_to_string(const PhilatelistTemplateValue *value)
{
  if (value == NULL) {
    return g_strdup("");
  }

  switch (value->type) {
    case PHILATELIST_TEMPLATE_VALUE_STRING:
    case PHILATELIST_TEMPLATE_VALUE_SAFE_STRING:
      return g_strdup(value->data.string_value);
    case PHILATELIST_TEMPLATE_VALUE_BOOL:
      return g_strdup(value->data.bool_value ? "true" : "false");
    case PHILATELIST_TEMPLATE_VALUE_INT64:
      return g_strdup_printf("%" G_GINT64_FORMAT, value->data.int64_value);
    default:
      return g_strdup("");
  }
}

static gchar *
escape_for_mode(const gchar *input,
                PhilatelistTemplateEscapeMode escape_mode)
{
  if (input == NULL) {
    return g_strdup("");
  }

  if (escape_mode == PHILATELIST_TEMPLATE_ESCAPE_NONE) {
    return g_strdup(input);
  }

  if (escape_mode == PHILATELIST_TEMPLATE_ESCAPE_HTML) {
    return g_markup_escape_text(input, -1);
  }

  if (escape_mode == PHILATELIST_TEMPLATE_ESCAPE_GEMTEXT) {
    GString *out = g_string_new(NULL);
    for (const gchar *cursor = input; *cursor != '\0'; cursor++) {
      guint8 ch = (guint8) *cursor;
      if (ch == '\r') {
        g_string_append_c(out, ' ');
      } else if (ch < 0x20 && ch != '\n' && ch != '\t') {
        g_string_append_c(out, ' ');
      } else {
        g_string_append_c(out, (gchar) ch);
      }
    }
    return g_string_free(out, FALSE);
  }

  return g_strdup(input);
}

static gboolean
render_output_node(const TemplateNode *node,
                   RenderContext *context,
                   GString *out)
{
  const PhilatelistTemplateValue *value = resolve_path(context->root, context->locals, node->expr);
  gchar *raw = value_to_string(value);
  gchar *escaped = NULL;

  if (node->raw_output || (value != NULL && value->type == PHILATELIST_TEMPLATE_VALUE_SAFE_STRING)) {
    g_string_append(out, raw);
  } else {
    escaped = escape_for_mode(raw, context->escape_mode);
    g_string_append(out, escaped);
  }

  g_free(escaped);
  g_free(raw);
  return TRUE;
}

static gboolean
render_include_node(PhilatelistTemplateEngine *engine,
                    const TemplateNode *node,
                    RenderContext *context,
                    GString *out,
                    GError **error)
{
  gchar *rendered = NULL;

  rendered = template_engine_render_internal(engine,
                                             node->expr,
                                             context->root,
                                             NULL,
                                             context->escape_mode,
                                             context->include_depth + 1,
                                             error);
  if (rendered == NULL) {
    return FALSE;
  }

  g_string_append(out, rendered);
  g_free(rendered);
  return TRUE;
}

static gboolean
render_nodes(PhilatelistTemplateEngine *engine,
             const GPtrArray *nodes,
             RenderContext *context,
             GString *out,
             GError **error)
{
  for (guint i = 0; i < nodes->len; i++) {
    TemplateNode *node = g_ptr_array_index((GPtrArray *) nodes, i);

    switch (node->type) {
      case TEMPLATE_NODE_TEXT:
        g_string_append(out, node->text);
        break;

      case TEMPLATE_NODE_OUTPUT:
        if (!render_output_node(node, context, out)) {
          return FALSE;
        }
        break;

      case TEMPLATE_NODE_IF: {
        const PhilatelistTemplateValue *value = resolve_path(context->root, context->locals, node->expr);
        if (value_truthy(value) &&
            !render_nodes(engine, node->children, context, out, error)) {
          return FALSE;
        }
        break;
      }

      case TEMPLATE_NODE_FOR: {
        const PhilatelistTemplateValue *value = resolve_path(context->root, context->locals, node->iter_expr);

        if (value == NULL || value->type != PHILATELIST_TEMPLATE_VALUE_LIST) {
          continue;
        }

        for (guint j = 0; j < value->data.list_value->len; j++) {
          LocalBinding *binding = g_new0(LocalBinding, 1);
          binding->name = g_strdup(node->loop_var);
          binding->value = g_ptr_array_index(value->data.list_value, j);
          g_ptr_array_add(context->locals, binding);
          if (!render_nodes(engine, node->children, context, out, error)) {
            g_ptr_array_remove_index(context->locals, context->locals->len - 1);
            return FALSE;
          }
          g_ptr_array_remove_index(context->locals, context->locals->len - 1);
        }
        break;
      }

      case TEMPLATE_NODE_INCLUDE:
        if (!render_include_node(engine, node, context, out, error)) {
          return FALSE;
        }
        break;
    }
  }

  return TRUE;
}

static gchar *
render_cache_build_key(const gchar *template_name,
                       guint64 signature,
                       const gchar *cache_key,
                       PhilatelistTemplateEscapeMode escape_mode)
{
  return g_strdup_printf("%s|%" G_GUINT64_FORMAT "|%u|%s",
                         template_name,
                         signature,
                         (guint) escape_mode,
                         cache_key != NULL ? cache_key : "");
}

static gchar *
render_cache_lookup(PhilatelistTemplateEngine *engine,
                    const gchar *key)
{
  RenderCacheEntry *entry = NULL;
  GList *link = NULL;
  gchar *output = NULL;

  g_mutex_lock(&engine->lock);
  entry = g_hash_table_lookup(engine->render_cache, key);
  if (entry != NULL && entry->expires_at < g_get_real_time()) {
    link = g_queue_find_custom(engine->render_cache_order, key, (GCompareFunc) g_strcmp0);
    if (link != NULL) {
      g_free(link->data);
      g_queue_delete_link(engine->render_cache_order, link);
    }
    g_hash_table_remove(engine->render_cache, key);
    entry = NULL;
  }
  if (entry != NULL) {
    output = g_strdup(entry->output);
  }
  g_mutex_unlock(&engine->lock);

  return output;
}

static void
render_cache_store(PhilatelistTemplateEngine *engine,
                   const gchar *key,
                   const gchar *output)
{
  RenderCacheEntry *entry = NULL;
  GList *existing = NULL;

  if (!engine->config.render_cache_enabled || engine->config.render_cache_entries == 0) {
    return;
  }

  entry = g_new0(RenderCacheEntry, 1);
  entry->output = g_strdup(output);
  entry->expires_at = g_get_real_time() +
                      ((gint64) engine->config.render_cache_ttl_sec * G_USEC_PER_SEC);

  g_mutex_lock(&engine->lock);
  g_hash_table_replace(engine->render_cache, g_strdup(key), entry);
  existing = g_queue_find_custom(engine->render_cache_order, key, (GCompareFunc) g_strcmp0);
  if (existing != NULL) {
    g_free(existing->data);
    g_queue_delete_link(engine->render_cache_order, existing);
  }
  g_queue_push_tail(engine->render_cache_order, g_strdup(key));

  while (g_hash_table_size(engine->render_cache) > engine->config.render_cache_entries) {
    gchar *oldest = g_queue_pop_head(engine->render_cache_order);
    if (oldest == NULL) {
      break;
    }
    g_hash_table_remove(engine->render_cache, oldest);
    g_free(oldest);
  }
  g_mutex_unlock(&engine->lock);
}

static CompiledTemplate *
template_engine_load_compiled(PhilatelistTemplateEngine *engine,
                              const gchar *template_name,
                              gboolean *owned,
                              GError **error)
{
  TemplateSource source = { 0 };
  CompiledTemplate *compiled = NULL;

  if (!template_source_load(engine, template_name, &source, error)) {
    return NULL;
  }

  if (engine->config.compiled_cache_enabled) {
    g_mutex_lock(&engine->lock);
    compiled = g_hash_table_lookup(engine->compiled_cache, template_name);
    if (compiled != NULL &&
        g_strcmp0(compiled->origin_id, source.origin_id) == 0 &&
        compiled->signature == source.signature) {
      g_mutex_unlock(&engine->lock);
      *owned = FALSE;
      template_source_clear(&source);
      return compiled;
    }
    g_mutex_unlock(&engine->lock);
  }

  compiled = compiled_template_from_source(&source, error);
  if (compiled == NULL) {
    template_source_clear(&source);
    return NULL;
  }

  if (engine->config.compiled_cache_enabled) {
    g_mutex_lock(&engine->lock);
    g_hash_table_replace(engine->compiled_cache, g_strdup(template_name), compiled);
    g_mutex_unlock(&engine->lock);
    *owned = FALSE;
  } else {
    *owned = TRUE;
  }

  template_source_clear(&source);
  return compiled;
}

static gchar *
template_engine_render_internal(PhilatelistTemplateEngine *engine,
                                const gchar *template_name,
                                const PhilatelistTemplateValue *context_value,
                                const gchar *cache_key,
                                PhilatelistTemplateEscapeMode escape_mode,
                                guint include_depth,
                                GError **error)
{
  gboolean owned_compiled = FALSE;
  CompiledTemplate *compiled = NULL;
  RenderContext context = { 0 };
  GString *builder = NULL;
  gchar *render_cache_key = NULL;
  gchar *cached_output = NULL;
  gchar *output = NULL;

  if (include_depth > 16) {
    g_set_error(error,
                PHILATELIST_TEMPLATE_ERROR,
                PHILATELIST_TEMPLATE_ERROR_RENDER,
                "template include depth exceeded");
    return NULL;
  }

  compiled = template_engine_load_compiled(engine, template_name, &owned_compiled, error);
  if (compiled == NULL) {
    return NULL;
  }

  if (cache_key != NULL && engine->config.render_cache_enabled && !compiled->uses_includes) {
    render_cache_key = render_cache_build_key(template_name, compiled->signature, cache_key, escape_mode);
    cached_output = render_cache_lookup(engine, render_cache_key);
    if (cached_output != NULL) {
      g_free(render_cache_key);
      if (owned_compiled) {
        compiled_template_free(compiled);
      }
      return cached_output;
    }
  }

  context.root = context_value;
  context.locals = g_ptr_array_new_with_free_func((GDestroyNotify) local_binding_free);
  context.escape_mode = escape_mode;
  context.include_depth = include_depth;

  builder = g_string_new(NULL);
  if (!render_nodes(engine, compiled->nodes, &context, builder, error)) {
    g_string_free(builder, TRUE);
    g_ptr_array_unref(context.locals);
    g_free(render_cache_key);
    if (owned_compiled) {
      compiled_template_free(compiled);
    }
    return NULL;
  }

  output = g_string_free(builder, FALSE);
  g_ptr_array_unref(context.locals);

  if (render_cache_key != NULL) {
    render_cache_store(engine, render_cache_key, output);
    g_free(render_cache_key);
  }

  if (owned_compiled) {
    compiled_template_free(compiled);
  }

  return output;
}

GQuark
philatelist_template_error_quark(void)
{
  return g_quark_from_static_string("philatelist-template-error");
}

void
philatelist_template_config_init_defaults(PhilatelistTemplateConfig *config)
{
  g_return_if_fail(config != NULL);

  memset(config, 0, sizeof(*config));
  config->system_dirs = g_ptr_array_new_with_free_func(g_free);
  config->compiled_cache_enabled = TRUE;
  config->render_cache_enabled = TRUE;
  config->render_cache_entries = 256;
  config->render_cache_ttl_sec = 60;
}

void
philatelist_template_config_clear(PhilatelistTemplateConfig *config)
{
  if (config == NULL) {
    return;
  }

  g_free(config->user_override_dir);
  g_clear_pointer(&config->system_dirs, g_ptr_array_unref);
  memset(config, 0, sizeof(*config));
}

PhilatelistTemplateEngine *
philatelist_template_engine_new(const PhilatelistTemplateConfig *config,
                                GError **error)
{
  PhilatelistTemplateEngine *engine = g_new0(PhilatelistTemplateEngine, 1);

  (void) error;

  philatelist_template_config_init_defaults(&engine->config);
  if (config != NULL) {
    if (config->user_override_dir != NULL) {
      engine->config.user_override_dir = g_strdup(config->user_override_dir);
    }
    engine->config.prefer_embedded = config->prefer_embedded;
    engine->config.compiled_cache_enabled = config->compiled_cache_enabled;
    engine->config.render_cache_enabled = config->render_cache_enabled;
    engine->config.render_cache_entries = config->render_cache_entries;
    engine->config.render_cache_ttl_sec = config->render_cache_ttl_sec;
    for (guint i = 0; config->system_dirs != NULL && i < config->system_dirs->len; i++) {
      g_ptr_array_add(engine->config.system_dirs,
                      g_strdup(g_ptr_array_index(config->system_dirs, i)));
    }
  }

  engine->compiled_cache = g_hash_table_new_full(g_str_hash,
                                                 g_str_equal,
                                                 g_free,
                                                 (GDestroyNotify) compiled_template_free);
  engine->render_cache = g_hash_table_new_full(g_str_hash,
                                               g_str_equal,
                                               g_free,
                                               (GDestroyNotify) render_cache_entry_free);
  engine->render_cache_order = g_queue_new();
  g_mutex_init(&engine->lock);

  return engine;
}

void
philatelist_template_engine_free(PhilatelistTemplateEngine *engine)
{
  if (engine == NULL) {
    return;
  }

  philatelist_template_config_clear(&engine->config);
  g_clear_pointer(&engine->compiled_cache, g_hash_table_unref);
  g_clear_pointer(&engine->render_cache, g_hash_table_unref);
  while (!g_queue_is_empty(engine->render_cache_order)) {
    g_free(g_queue_pop_head(engine->render_cache_order));
  }
  g_clear_pointer(&engine->render_cache_order, g_queue_free);
  g_mutex_clear(&engine->lock);
  g_free(engine);
}

PhilatelistTemplateValue *
philatelist_template_value_new_object(void)
{
  PhilatelistTemplateValue *value = g_new0(PhilatelistTemplateValue, 1);
  value->type = PHILATELIST_TEMPLATE_VALUE_OBJECT;
  value->data.object_value = g_hash_table_new_full(g_str_hash,
                                                   g_str_equal,
                                                   g_free,
                                                   (GDestroyNotify) philatelist_template_value_free);
  return value;
}

PhilatelistTemplateValue *
philatelist_template_value_new_list(void)
{
  PhilatelistTemplateValue *value = g_new0(PhilatelistTemplateValue, 1);
  value->type = PHILATELIST_TEMPLATE_VALUE_LIST;
  value->data.list_value = g_ptr_array_new_with_free_func((GDestroyNotify) philatelist_template_value_free);
  return value;
}

PhilatelistTemplateValue *
philatelist_template_value_new_string(const gchar *value)
{
  PhilatelistTemplateValue *result = g_new0(PhilatelistTemplateValue, 1);
  result->type = PHILATELIST_TEMPLATE_VALUE_STRING;
  result->data.string_value = g_strdup(value != NULL ? value : "");
  return result;
}

PhilatelistTemplateValue *
philatelist_template_value_new_safe_string(const gchar *value)
{
  PhilatelistTemplateValue *result = g_new0(PhilatelistTemplateValue, 1);
  result->type = PHILATELIST_TEMPLATE_VALUE_SAFE_STRING;
  result->data.string_value = g_strdup(value != NULL ? value : "");
  return result;
}

PhilatelistTemplateValue *
philatelist_template_value_new_bool(gboolean value)
{
  PhilatelistTemplateValue *result = g_new0(PhilatelistTemplateValue, 1);
  result->type = PHILATELIST_TEMPLATE_VALUE_BOOL;
  result->data.bool_value = value;
  return result;
}

PhilatelistTemplateValue *
philatelist_template_value_new_int64(gint64 value)
{
  PhilatelistTemplateValue *result = g_new0(PhilatelistTemplateValue, 1);
  result->type = PHILATELIST_TEMPLATE_VALUE_INT64;
  result->data.int64_value = value;
  return result;
}

void
philatelist_template_value_object_set_take(PhilatelistTemplateValue *object_value,
                                           const gchar *key,
                                           PhilatelistTemplateValue *child_value)
{
  g_return_if_fail(object_value != NULL);
  g_return_if_fail(object_value->type == PHILATELIST_TEMPLATE_VALUE_OBJECT);
  g_return_if_fail(key != NULL);

  g_hash_table_replace(object_value->data.object_value, g_strdup(key), child_value);
}

void
philatelist_template_value_list_append_take(PhilatelistTemplateValue *list_value,
                                            PhilatelistTemplateValue *child_value)
{
  g_return_if_fail(list_value != NULL);
  g_return_if_fail(list_value->type == PHILATELIST_TEMPLATE_VALUE_LIST);

  g_ptr_array_add(list_value->data.list_value, child_value);
}

void
philatelist_template_value_free(PhilatelistTemplateValue *value)
{
  if (value == NULL) {
    return;
  }

  switch (value->type) {
    case PHILATELIST_TEMPLATE_VALUE_STRING:
    case PHILATELIST_TEMPLATE_VALUE_SAFE_STRING:
      g_free(value->data.string_value);
      break;
    case PHILATELIST_TEMPLATE_VALUE_OBJECT:
      g_clear_pointer(&value->data.object_value, g_hash_table_unref);
      break;
    case PHILATELIST_TEMPLATE_VALUE_LIST:
      g_clear_pointer(&value->data.list_value, g_ptr_array_unref);
      break;
    default:
      break;
  }

  g_free(value);
}

gchar *
philatelist_template_engine_render(PhilatelistTemplateEngine *engine,
                                   const gchar *template_name,
                                   const PhilatelistTemplateValue *context,
                                   const gchar *cache_key,
                                   PhilatelistTemplateEscapeMode escape_mode,
                                   GError **error)
{
  g_return_val_if_fail(engine != NULL, NULL);

  return template_engine_render_internal(engine,
                                         template_name,
                                         context,
                                         cache_key,
                                         escape_mode,
                                         0,
                                         error);
}
