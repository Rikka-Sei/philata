#include "tmpl_renderer.h"

static gchar *eval_attr(const gchar *expr, GHashTable *ctx) {
  if (!expr) return g_strdup("");
  if (expr[0] == '"') {
    gsize len = strlen(expr);
    if (len >= 2 && expr[len-1] == '"') return g_strndup(expr + 1, len - 2);
    return g_strdup(expr + 1);
  }
  gchar **parts = g_strsplit(expr, ".", 2);
  TmplValue *v = g_hash_table_lookup(ctx, parts[0]);
  if (!v) { g_strfreev(parts); return g_strdup(expr); }
  if (parts[1] && tmpl_value_type(v) == TMPL_VAL_MAP) {
    TmplValue *inner = tmpl_value_map_get(v, parts[1]);
    if (inner && tmpl_value_type(inner) == TMPL_VAL_STR) {
      gchar *r = g_strdup(tmpl_value_as_str(inner));
      g_strfreev(parts); return r;
    }
  }
  g_strfreev(parts);
  return g_strdup(expr);
}

static gchar *render_node(const TmplAstNode *n, GHashTable *ctx, GPtrArray *providers, GError **error);

static gchar *render_children(GPtrArray *children, GHashTable *ctx, GPtrArray *providers, GError **error) {
  GString *out = g_string_new(NULL);
  for (guint i = 0; children && i < children->len; i++) {
    gchar *s = render_node(g_ptr_array_index(children, i), ctx, providers, error);
    if (!s) { g_string_free(out, TRUE); return NULL; }
    g_string_append(out, s); g_free(s);
  }
  return g_string_free(out, FALSE);
}

static gchar *render_element(const TmplAstNode *n, GHashTable *ctx, GPtrArray *providers, GError **error) {
  GString *out = g_string_new(NULL);
  g_string_append_printf(out, "<%s", n->element.tag);
  for (guint i = 0; n->element.attrs && i < n->element.attrs->len; i++) {
    TmplAstNode *attr = g_ptr_array_index(n->element.attrs, i);
    gchar *val = eval_attr(attr->attr.value_expr, ctx);
    gchar *escaped = g_markup_escape_text(val, -1);
    g_string_append_printf(out, " %s=\"%s\"", attr->attr.name, escaped);
    g_free(val); g_free(escaped);
  }
  if (n->element.is_void) {
    g_string_append(out, ">");
  } else {
    g_string_append(out, ">");
    gchar *children = render_children(n->element.children, ctx, providers, error);
    if (!children) { g_string_free(out, TRUE); return NULL; }
    g_string_append(out, children); g_free(children);
    g_string_append_printf(out, "</%s>", n->element.tag);
  }
  return g_string_free(out, FALSE);
}

static gchar *render_block(const TmplAstNode *n, GHashTable *ctx, GPtrArray *providers, GError **error) {
  for (guint i = 0; providers && i < providers->len; i++) {
    TmplBlockProvider *p = g_ptr_array_index(providers, i);
    if (g_strcmp0(p->name, n->block.name) == 0) return p->render(n, ctx, error);
  }
  g_set_error(error, g_quark_from_static_string("tmpl-renderer"), 1, "unknown block: %s", n->block.name);
  return NULL;
}

static gchar *render_node(const TmplAstNode *n, GHashTable *ctx, GPtrArray *providers, GError **error) {
  switch (n->type) {
    case TMPL_AST_TEMPLATE: return render_children(n->template.body, ctx, providers, error);
    case TMPL_AST_ELEMENT: return render_element(n, ctx, providers, error);
    case TMPL_AST_TEXT: return g_strdup(n->text.content);
    case TMPL_AST_BLOCK: return render_block(n, ctx, providers, error);
    default: return g_strdup("");
  }
}

gchar *tmpl_render(const TmplAstNode *ast, GHashTable *ctx, GPtrArray *providers, GError **error) {
  return render_node(ast, ctx, providers, error);
}
