#include "philatelist/comment.h"
#include "philatelist/i18n.h"
#include "philatelist/render.h"
#include "philatelist/template.h"
#include "template_value_internal.h"
#include "tmpl_engine.h"
#include "tmpl_value.h"

extern const TmplBlockProvider tmpl_std_block_for;
extern const TmplBlockProvider tmpl_std_block_if;

static GHashTable *tmpl_context_from_legacy(PhilatelistTemplateValue *v);

typedef struct {
  PhilatelistTemplateEngine *engine;
  TmplEngine *new_engine;
} PhilatelistRenderer;

static GMutex renderer_lock;
static PhilatelistRenderer *global_renderer = NULL;

/* i18n：全局只读翻译目录（应用启动注入）+ 每线程当前请求 locale（HTTP 工作线程
 * 每请求设置）。如此既线程安全又支持 per-request 语言，无需全局 setlocale（§5.5）。 */
static PhilatelistI18n *render_i18n = NULL;       /* 当前生效目录（注入或 configure 加载） */
static PhilatelistI18n *render_owned_i18n = NULL; /* configure 加载、render 拥有并负责释放 */
static GPrivate render_locale_private = G_PRIVATE_INIT(g_free);

void
philatelist_render_set_i18n(PhilatelistI18n *i18n)
{
  render_i18n = i18n;
}

void
philatelist_render_set_request_locale(const gchar *locale)
{
  g_private_replace(&render_locale_private, locale != NULL ? g_strdup(locale) : NULL);
}

/* 翻译 UI 键：用注入的全局目录 + 本线程当前请求 locale；未配置则原样返回键名。 */
static const gchar *
render_tr(const gchar *key)
{
  if (render_i18n == NULL) {
    return key;
  }
  return philatelist_i18n_translate(render_i18n, g_private_get(&render_locale_private), key);
}

void
philatelist_render_apply_request_locale(const gchar *accept_language)
{
  if (render_i18n != NULL) {
    gchar *locale = philatelist_i18n_negotiate_locale(render_i18n, accept_language);
    philatelist_render_set_request_locale(locale);
    g_free(locale);
  } else {
    philatelist_render_set_request_locale(NULL);
  }
}

static PhilatelistRenderer *
renderer_new_from_config(const PhilatelistConfig *config,
                         GError **error)
{
  PhilatelistTemplateConfig template_config;
  PhilatelistRenderer *renderer = NULL;

  philatelist_template_config_init_defaults(&template_config);
  if (config != NULL) {
    g_free(template_config.user_override_dir);
    template_config.user_override_dir = g_strdup(config->template_user_override_dir);
    template_config.prefer_embedded = config->template_prefer_embedded;
    template_config.compiled_cache_enabled = config->template_compiled_cache_enabled;
    template_config.render_cache_enabled = config->template_render_cache_enabled;
    template_config.render_cache_entries = config->template_render_cache_entries;
    template_config.render_cache_ttl_sec = config->template_render_cache_ttl_sec;
    g_ptr_array_set_size(template_config.system_dirs, 0);
    for (guint i = 0; config->template_system_dirs != NULL && i < config->template_system_dirs->len; i++) {
      g_ptr_array_add(template_config.system_dirs,
                      g_strdup(g_ptr_array_index(config->template_system_dirs, i)));
    }
  }

  renderer = g_new0(PhilatelistRenderer, 1);
  renderer->engine = philatelist_template_engine_new(&template_config, error);
  philatelist_template_config_clear(&template_config);

  if (renderer->engine == NULL) {
    g_free(renderer);
    return NULL;
  }

  return renderer;
}

static void
renderer_free(PhilatelistRenderer *renderer)
{
  if (renderer == NULL) {
    return;
  }

  philatelist_template_engine_free(renderer->engine);
  if (renderer->new_engine) tmpl_engine_free(renderer->new_engine);
  g_free(renderer);
}

static PhilatelistRenderer *
renderer_ensure_default(void)
{
  GError *error = NULL;

  g_mutex_lock(&renderer_lock);
  if (global_renderer == NULL) {
    global_renderer = renderer_new_from_config(NULL, &error);
    if (global_renderer == NULL && error != NULL) {
      g_warning("failed to initialize default renderer: %s", error->message);
      g_clear_error(&error);
    }
    if (global_renderer) {
      global_renderer->new_engine = tmpl_engine_new(&error);
      if (global_renderer->new_engine) {
        tmpl_engine_register_block(global_renderer->new_engine, &tmpl_std_block_for);
        tmpl_engine_register_block(global_renderer->new_engine, &tmpl_std_block_if);
        tmpl_engine_load(global_renderer->new_engine, "error-page",
          "{ title: str, message: str }:{html {head {meta <charset: \"utf-8\"> {}}body {h1 <content: title> {}p <content: message> {}}}}",
          NULL);
        tmpl_engine_load(global_renderer->new_engine, "home.html.ntpl",
          "{ heading: str, summary: str, show_link: bool, collections: list<{ slug: str, title: str }> }:{html{head{meta <charset: \"utf-8\">{}}body{h1 <content: heading>{}p <content: summary>{}tmpl:if <cond: \"show_link\">{a <href: \"/collections\", content: \"查看收藏\">{}}ul{tmpl:for <iter: \"collections\", item: \"c\">{li{a <href: \"/collections/\", content: c.title>{}}}}}}}",
          NULL);
      }
    }
  }
  g_mutex_unlock(&renderer_lock);

  return global_renderer;
}

static PhilatelistTemplateValue *
build_nav_items(void)
{
  PhilatelistTemplateValue *items = philatelist_template_value_new_list();
  PhilatelistTemplateValue *item = NULL;

  item = philatelist_template_value_new_object();
  philatelist_template_value_object_set_take(item, "href",
                                             philatelist_template_value_new_string("/"));
  philatelist_template_value_object_set_take(item, "label",
                                             philatelist_template_value_new_string(render_tr("nav.home")));
  philatelist_template_value_list_append_take(items, item);

  item = philatelist_template_value_new_object();
  philatelist_template_value_object_set_take(item, "href",
                                             philatelist_template_value_new_string("/collections"));
  philatelist_template_value_object_set_take(item, "label",
                                             philatelist_template_value_new_string(render_tr("nav.collections")));
  philatelist_template_value_list_append_take(items, item);

  item = philatelist_template_value_new_object();
  philatelist_template_value_object_set_take(item, "href",
                                             philatelist_template_value_new_string("/admin/login"));
  philatelist_template_value_object_set_take(item, "label",
                                             philatelist_template_value_new_string(render_tr("nav.admin_login")));
  philatelist_template_value_list_append_take(items, item);

  return items;
}

static PhilatelistTemplateValue *
build_base_context(const gchar *title,
                   const gchar *heading,
                   const gchar *summary)
{
  PhilatelistTemplateValue *root = philatelist_template_value_new_object();
  PhilatelistTemplateValue *site = philatelist_template_value_new_object();
  PhilatelistTemplateValue *page = philatelist_template_value_new_object();

  philatelist_template_value_object_set_take(site, "title",
                                             philatelist_template_value_new_string("Philatelist"));
  philatelist_template_value_object_set_take(root, "site", site);
  philatelist_template_value_object_set_take(root, "nav_items", build_nav_items());

  philatelist_template_value_object_set_take(page, "title",
                                             philatelist_template_value_new_string(title));
  philatelist_template_value_object_set_take(page, "heading",
                                             philatelist_template_value_new_string(heading));
  philatelist_template_value_object_set_take(page, "summary",
                                             philatelist_template_value_new_string(summary));
  philatelist_template_value_object_set_take(root, "page", page);

  return root;
}

static PhilatelistTemplateValue *
build_base_context_with_page(const gchar *title,
                             const gchar *heading,
                             const gchar *summary,
                             PhilatelistTemplateValue **page_out)
{
  PhilatelistTemplateValue *root = philatelist_template_value_new_object();
  PhilatelistTemplateValue *site = philatelist_template_value_new_object();
  PhilatelistTemplateValue *page = philatelist_template_value_new_object();

  philatelist_template_value_object_set_take(site, "title",
                                             philatelist_template_value_new_string("Philatelist"));
  philatelist_template_value_object_set_take(root, "site", site);
  philatelist_template_value_object_set_take(root, "nav_items", build_nav_items());
  philatelist_template_value_object_set_take(page, "title",
                                             philatelist_template_value_new_string(title));
  philatelist_template_value_object_set_take(page, "heading",
                                             philatelist_template_value_new_string(heading));
  philatelist_template_value_object_set_take(page, "summary",
                                             philatelist_template_value_new_string(summary));
  philatelist_template_value_object_set_take(root, "page", page);

  if (page_out != NULL) {
    *page_out = page;
  }

  return root;
}

static PhilatelistTemplateValue *
build_collection_value(const PhilatelistCollection *collection)
{
  PhilatelistTemplateValue *value = philatelist_template_value_new_object();

  philatelist_template_value_object_set_take(value, "id",
                                             philatelist_template_value_new_int64(collection != NULL ? collection->id : 0));
  philatelist_template_value_object_set_take(value, "slug",
                                             philatelist_template_value_new_string(collection != NULL ? collection->slug : ""));
  philatelist_template_value_object_set_take(value, "title",
                                             philatelist_template_value_new_string(collection != NULL ? collection->title : ""));
  philatelist_template_value_object_set_take(value, "description",
                                             philatelist_template_value_new_string(collection != NULL ? collection->description : ""));
  philatelist_template_value_object_set_take(value, "is_public",
                                             philatelist_template_value_new_bool(collection != NULL && collection->is_public));

  return value;
}

static PhilatelistTemplateValue *
build_collection_list_value(const GPtrArray *collections)
{
  PhilatelistTemplateValue *list = philatelist_template_value_new_list();

  if (collections == NULL) {
    return list;
  }

  for (guint i = 0; i < collections->len; i++) {
    philatelist_template_value_list_append_take(list,
                                                build_collection_value(g_ptr_array_index((GPtrArray *) collections, i)));
  }

  return list;
}

static PhilatelistTemplateValue *
build_stamp_value(const PhilatelistStamp *stamp)
{
  PhilatelistTemplateValue *value = philatelist_template_value_new_object();

  philatelist_template_value_object_set_take(value, "id",
                                             philatelist_template_value_new_int64(stamp != NULL ? stamp->id : 0));
  philatelist_template_value_object_set_take(value, "collection_id",
                                             philatelist_template_value_new_int64(stamp != NULL ? stamp->collection_id : 0));
  philatelist_template_value_object_set_take(value, "title",
                                             philatelist_template_value_new_string(stamp != NULL ? stamp->title : ""));
  philatelist_template_value_object_set_take(value, "description",
                                             philatelist_template_value_new_string(stamp != NULL ? stamp->description : ""));
  philatelist_template_value_object_set_take(value, "image_path",
                                             philatelist_template_value_new_string(stamp != NULL ? stamp->image_path : ""));
  /* 非 GPS 的 EXIF 字段对公众可见；GPS 默认不放入公开上下文（§4.5）。 */
  philatelist_template_value_object_set_take(value, "exif_taken_at",
                                             philatelist_template_value_new_string(stamp != NULL && stamp->exif_taken_at != NULL ? stamp->exif_taken_at : ""));
  philatelist_template_value_object_set_take(value, "exif_camera_make",
                                             philatelist_template_value_new_string(stamp != NULL && stamp->exif_camera_make != NULL ? stamp->exif_camera_make : ""));
  philatelist_template_value_object_set_take(value, "exif_camera_model",
                                             philatelist_template_value_new_string(stamp != NULL && stamp->exif_camera_model != NULL ? stamp->exif_camera_model : ""));

  return value;
}

static PhilatelistTemplateValue *
build_stamp_list_value(const GPtrArray *stamps)
{
  PhilatelistTemplateValue *list = philatelist_template_value_new_list();

  if (stamps == NULL) {
    return list;
  }

  for (guint i = 0; i < stamps->len; i++) {
    philatelist_template_value_list_append_take(list,
                                                build_stamp_value(g_ptr_array_index((GPtrArray *) stamps, i)));
  }

  return list;
}

static PhilatelistTemplateValue *
build_tag_value(const PhilatelistTag *tag)
{
  PhilatelistTemplateValue *value = philatelist_template_value_new_object();

  philatelist_template_value_object_set_take(value, "id",
                                             philatelist_template_value_new_int64(tag != NULL ? tag->id : 0));
  philatelist_template_value_object_set_take(value, "category",
                                             philatelist_template_value_new_string(tag != NULL ? tag->category : ""));
  philatelist_template_value_object_set_take(value, "value",
                                             philatelist_template_value_new_string(tag != NULL ? tag->value : ""));
  return value;
}

static PhilatelistTemplateValue *
build_tag_list_value(const GPtrArray *tags)
{
  PhilatelistTemplateValue *list = philatelist_template_value_new_list();

  if (tags == NULL) {
    return list;
  }

  for (guint i = 0; i < tags->len; i++) {
    philatelist_template_value_list_append_take(list,
                                                build_tag_value(g_ptr_array_index((GPtrArray *) tags, i)));
  }

  return list;
}

static PhilatelistTemplateValue *
build_comment_value(const PhilatelistComment *comment)
{
  PhilatelistTemplateValue *value = philatelist_template_value_new_object();

  philatelist_template_value_object_set_take(value, "id",
                                             philatelist_template_value_new_int64(comment != NULL ? comment->id : 0));
  philatelist_template_value_object_set_take(value, "author_name",
                                             philatelist_template_value_new_string(comment != NULL ? comment->author_name : ""));
  philatelist_template_value_object_set_take(value, "body",
                                             philatelist_template_value_new_string(comment != NULL ? comment->body : ""));
  philatelist_template_value_object_set_take(value, "created_at",
                                             philatelist_template_value_new_string(comment != NULL ? comment->created_at : ""));
  return value;
}

static PhilatelistTemplateValue *
build_comment_list_value(const GPtrArray *comments)
{
  PhilatelistTemplateValue *list = philatelist_template_value_new_list();

  if (comments == NULL) {
    return list;
  }

  for (guint i = 0; i < comments->len; i++) {
    philatelist_template_value_list_append_take(list,
                                                build_comment_value(g_ptr_array_index((GPtrArray *) comments, i)));
  }

  return list;
}

static PhilatelistTemplateValue *
build_collection_revision_value(const PhilatelistCollectionRevision *revision)
{
  PhilatelistTemplateValue *value = philatelist_template_value_new_object();

  philatelist_template_value_object_set_take(value, "id",
                                             philatelist_template_value_new_int64(revision != NULL ? revision->id : 0));
  philatelist_template_value_object_set_take(value, "slug",
                                             philatelist_template_value_new_string(revision != NULL ? revision->slug : ""));
  philatelist_template_value_object_set_take(value, "title",
                                             philatelist_template_value_new_string(revision != NULL ? revision->title : ""));
  philatelist_template_value_object_set_take(value, "description",
                                             philatelist_template_value_new_string(revision != NULL ? revision->description : ""));
  philatelist_template_value_object_set_take(value, "is_public",
                                             philatelist_template_value_new_bool(revision != NULL && revision->is_public));
  philatelist_template_value_object_set_take(value, "revision_action",
                                             philatelist_template_value_new_string(revision != NULL ? revision->revision_action : ""));
  philatelist_template_value_object_set_take(value, "recorded_at",
                                             philatelist_template_value_new_string(revision != NULL ? revision->recorded_at : ""));
  return value;
}

static PhilatelistTemplateValue *
build_collection_revision_list_value(const GPtrArray *revisions)
{
  PhilatelistTemplateValue *list = philatelist_template_value_new_list();

  if (revisions == NULL) {
    return list;
  }

  for (guint i = 0; i < revisions->len; i++) {
    philatelist_template_value_list_append_take(list,
                                                build_collection_revision_value(g_ptr_array_index((GPtrArray *) revisions, i)));
  }

  return list;
}

static GPtrArray *
build_sample_collections(void)
{
  GPtrArray *collections = g_ptr_array_new_with_free_func((GDestroyNotify) philatelist_collection_free);
  PhilatelistCollection *collection = g_new0(PhilatelistCollection, 1);

  collection->id = 1;
  collection->slug = g_strdup("sample-collection");
  collection->title = g_strdup("示例收藏");
  collection->description = g_strdup("示例收藏将在这里显示。");
  collection->is_public = TRUE;
  g_ptr_array_add(collections, collection);

  return collections;
}

static gchar *
render_template_with_fallback(const gchar *template_name,
                              PhilatelistTemplateValue *context,
                              const gchar *cache_key,
                              PhilatelistTemplateEscapeMode escape_mode,
                              const gchar *fallback_output)
{
  PhilatelistRenderer *renderer = renderer_ensure_default();
  gchar *rendered = NULL;
  GError *error = NULL;

  if (renderer && renderer->new_engine) {
    const gchar *ntpl_name = template_name;
    gchar *dot_tpl = strstr(ntpl_name, ".tpl");
    gchar ntpl_buf[256];
    if (dot_tpl) {
      gsize len = dot_tpl - ntpl_name;
      g_snprintf(ntpl_buf, sizeof(ntpl_buf), "%.*s.ntpl", (int)len, ntpl_name);
      ntpl_name = ntpl_buf;
    }
    GHashTable *new_ctx = context ? tmpl_context_from_legacy(context) : NULL;
    rendered = tmpl_engine_render(renderer->new_engine, ntpl_name, new_ctx, &error);
    if (new_ctx) g_hash_table_unref(new_ctx);
    if (rendered) { philatelist_template_value_free(context); return rendered; }
    if (error) g_clear_error(&error);
  }

  if (renderer != NULL) {
    rendered = philatelist_template_engine_render(renderer->engine,
                                                  template_name, context, cache_key,
                                                  escape_mode, &error);
    if (rendered == NULL && error != NULL) {
      g_warning("template render failed for %s: %s", template_name, error->message);
      g_clear_error(&error);
    }
  }

  philatelist_template_value_free(context);
  if (rendered != NULL) return rendered;
  return g_strdup(fallback_output);
}

static TmplValue *
tmpl_value_from_legacy_value(const PhilatelistTemplateValue *legacy)
{
  TmplValue *mapped = NULL;

  if (legacy == NULL) {
    return tmpl_value_new_null();
  }

  switch (legacy->type) {
    case PHILATELIST_TEMPLATE_VALUE_STRING:
    case PHILATELIST_TEMPLATE_VALUE_SAFE_STRING:
      return tmpl_value_new_str(legacy->data.string_value != NULL ? legacy->data.string_value : "");
    case PHILATELIST_TEMPLATE_VALUE_BOOL:
      return tmpl_value_new_bool(legacy->data.bool_value);
    case PHILATELIST_TEMPLATE_VALUE_INT64:
      return tmpl_value_new_int(legacy->data.int64_value);
    case PHILATELIST_TEMPLATE_VALUE_LIST:
      mapped = tmpl_value_new_list();
      for (guint i = 0; legacy->data.list_value != NULL && i < legacy->data.list_value->len; i++) {
        PhilatelistTemplateValue *child = g_ptr_array_index(legacy->data.list_value, i);
        tmpl_value_list_append(mapped, tmpl_value_from_legacy_value(child));
      }
      return mapped;
    case PHILATELIST_TEMPLATE_VALUE_OBJECT: {
      GHashTableIter iter;
      gpointer key = NULL;
      gpointer value = NULL;

      mapped = tmpl_value_new_map();
      if (legacy->data.object_value != NULL) {
        g_hash_table_iter_init(&iter, legacy->data.object_value);
        while (g_hash_table_iter_next(&iter, &key, &value)) {
          tmpl_value_map_set(mapped,
                             (const gchar *) key,
                             tmpl_value_from_legacy_value((PhilatelistTemplateValue *) value));
        }
      }
      return mapped;
    }
    default:
      return tmpl_value_new_null();
  }
}

static GHashTable *
tmpl_context_from_legacy(PhilatelistTemplateValue *legacy)
{
  GHashTable *ctx = g_hash_table_new_full(g_str_hash,
                                          g_str_equal,
                                          g_free,
                                          (GDestroyNotify) tmpl_value_free);

  if (legacy == NULL || legacy->type != PHILATELIST_TEMPLATE_VALUE_OBJECT ||
      legacy->data.object_value == NULL) {
    return ctx;
  }

  {
    GHashTableIter iter;
    gpointer key = NULL;
    gpointer value = NULL;

    g_hash_table_iter_init(&iter, legacy->data.object_value);
    while (g_hash_table_iter_next(&iter, &key, &value)) {
      g_hash_table_insert(ctx,
                          g_strdup((const gchar *) key),
                          tmpl_value_from_legacy_value((PhilatelistTemplateValue *) value));
    }
  }
  return ctx;
}

gboolean
philatelist_render_configure(const PhilatelistConfig *config,
                             GError **error)
{
  PhilatelistRenderer *renderer = renderer_new_from_config(config, error);

  if (renderer == NULL) {
    return FALSE;
  }

  g_mutex_lock(&renderer_lock);
  renderer_free(global_renderer);
  global_renderer = renderer;
  g_mutex_unlock(&renderer_lock);

  /* 加载 UI 翻译目录（§5.5）；失败则降级为不翻译（显示键名），但不阻断启动。 */
  if (config != NULL && config->locale_dir != NULL && config->locale_dir[0] != '\0') {
    PhilatelistI18n *loaded = philatelist_i18n_new(config->locale_dir, "zh", NULL);
    if (loaded != NULL) {
      g_clear_pointer(&render_owned_i18n, philatelist_i18n_free);
      render_owned_i18n = loaded;
      render_i18n = loaded;
    }
  }
  return TRUE;
}

void
philatelist_render_shutdown(void)
{
  g_mutex_lock(&renderer_lock);
  renderer_free(global_renderer);
  global_renderer = NULL;
  if (render_i18n == render_owned_i18n) {
    render_i18n = NULL;
  }
  g_clear_pointer(&render_owned_i18n, philatelist_i18n_free);
  g_mutex_unlock(&renderer_lock);
}

gchar *
philatelist_render_public_homepage(void)
{
  GPtrArray *collections = build_sample_collections();
  gchar *html = philatelist_render_public_homepage_with_collections(collections, NULL);

  g_ptr_array_unref(collections);
  return html;
}

gchar *
philatelist_render_collection_listing(void)
{
  GPtrArray *collections = build_sample_collections();
  gchar *html = philatelist_render_collection_listing_with_items(collections);

  g_ptr_array_unref(collections);
  return html;
}

gchar *
philatelist_render_public_homepage_with_collections(const GPtrArray *collections,
                                                    const GPtrArray *tags)
{
  PhilatelistTemplateValue *context = build_base_context("Philatelist",
                                                         "公开收藏",
                                                         "浏览按主题整理的邮票收藏。");
  PhilatelistTemplateValue *page = philatelist_template_value_new_object();

  philatelist_template_value_object_set_take(page, "title",
                                             philatelist_template_value_new_string("Philatelist"));
  philatelist_template_value_object_set_take(page, "heading",
                                             philatelist_template_value_new_string("公开收藏"));
  philatelist_template_value_object_set_take(page, "summary",
                                             philatelist_template_value_new_string("浏览按主题整理的邮票收藏。"));
  philatelist_template_value_object_set_take(page, "show_collections_link",
                                             philatelist_template_value_new_bool(TRUE));
  philatelist_template_value_object_set_take(context, "page", page);
  philatelist_template_value_object_set_take(context, "collections",
                                             build_collection_list_value(collections));
  philatelist_template_value_object_set_take(context, "tags",
                                             build_tag_list_value(tags));

  return render_template_with_fallback("public/home.html.tpl",
                                       context,
                                       "public-home-html",
                                       PHILATELIST_TEMPLATE_ESCAPE_HTML,
                                       "<!DOCTYPE html><html><body><h1>Philatelist</h1><a href=\"/collections\">收藏</a></body></html>");
}

gchar *
philatelist_render_collection_listing_with_items(const GPtrArray *collections)
{
  PhilatelistTemplateValue *context = build_base_context("Collections",
                                                         "收藏列表",
                                                         "公开收藏列表。");
  philatelist_template_value_object_set_take(context, "collections",
                                             build_collection_list_value(collections));

  return render_template_with_fallback("public/collections.html.tpl",
                                       context,
                                       "public-collections-html",
                                       PHILATELIST_TEMPLATE_ESCAPE_HTML,
                                       "<!DOCTYPE html><html><body><h1>Collections</h1></body></html>");
}

gchar *
philatelist_render_collection_detail(const PhilatelistCollection *collection)
{
  return philatelist_render_collection_detail_with_stamps(collection, NULL);
}

gchar *
philatelist_render_collection_detail_with_stamps(const PhilatelistCollection *collection,
                                                 const GPtrArray *stamps)
{
  PhilatelistTemplateValue *context = build_base_context(collection != NULL ? collection->title : "Collection",
                                                         collection != NULL ? collection->title : "Collection",
                                                         collection != NULL ? collection->description : "");
  philatelist_template_value_object_set_take(context, "collection",
                                             build_collection_value(collection));
  philatelist_template_value_object_set_take(context, "stamps",
                                             build_stamp_list_value(stamps));

  return render_template_with_fallback("public/collection.html.tpl",
                                       context,
                                       NULL,
                                       PHILATELIST_TEMPLATE_ESCAPE_HTML,
                                       "<!DOCTYPE html><html><body><h1>Collection</h1></body></html>");
}

gchar *
philatelist_render_admin_login(void)
{
  PhilatelistTemplateValue *context = build_base_context("Admin Login",
                                                         "管理登录",
                                                         "请输入管理员凭据。");

  return render_template_with_fallback("admin/login.html.tpl",
                                       context,
                                       NULL,
                                       PHILATELIST_TEMPLATE_ESCAPE_HTML,
                                       "<!DOCTYPE html><html><body><form action=\"/admin/login\" method=\"post\"></form></body></html>");
}

gchar *
philatelist_render_admin_dashboard(const GPtrArray *collections,
                                   const gchar *csrf_token)
{
  PhilatelistTemplateValue *page = NULL;
  PhilatelistTemplateValue *context = build_base_context_with_page("Admin",
                                                                   "管理面板",
                                                                   "管理收藏与内容。",
                                                                   &page);

  philatelist_template_value_object_set_take(page, "csrf_token",
                                             philatelist_template_value_new_string(csrf_token != NULL ? csrf_token : ""));
  philatelist_template_value_object_set_take(context, "collections",
                                             build_collection_list_value(collections));

  return render_template_with_fallback("admin/dashboard.html.tpl",
                                       context,
                                       NULL,
                                       PHILATELIST_TEMPLATE_ESCAPE_HTML,
                                       "<!DOCTYPE html><html><body><h1>Admin</h1></body></html>");
}

gchar *
philatelist_render_admin_collection_form(const gchar *error_message,
                                         const gchar *slug,
                                         const gchar *title,
                                         const gchar *description,
                                         gboolean is_public,
                                         const gchar *csrf_token)
{
  PhilatelistTemplateValue *context = build_base_context("New Collection",
                                                         "新建收藏",
                                                         "创建一个新的收藏。");
  PhilatelistTemplateValue *page = philatelist_template_value_new_object();
  PhilatelistTemplateValue *form = philatelist_template_value_new_object();

  philatelist_template_value_object_set_take(page, "title",
                                             philatelist_template_value_new_string("New Collection"));
  philatelist_template_value_object_set_take(page, "heading",
                                             philatelist_template_value_new_string("新建收藏"));
  philatelist_template_value_object_set_take(page, "summary",
                                             philatelist_template_value_new_string("创建一个新的收藏。"));
  philatelist_template_value_object_set_take(page, "error_message",
                                             philatelist_template_value_new_string(error_message != NULL ? error_message : ""));
  philatelist_template_value_object_set_take(page, "csrf_token",
                                             philatelist_template_value_new_string(csrf_token != NULL ? csrf_token : ""));
  philatelist_template_value_object_set_take(page, "form_action",
                                             philatelist_template_value_new_string("/admin/collections"));
  philatelist_template_value_object_set_take(page, "submit_label",
                                             philatelist_template_value_new_string("创建"));
  philatelist_template_value_object_set_take(form, "slug",
                                             philatelist_template_value_new_string(slug != NULL ? slug : ""));
  philatelist_template_value_object_set_take(form, "title",
                                             philatelist_template_value_new_string(title != NULL ? title : ""));
  philatelist_template_value_object_set_take(form, "description",
                                             philatelist_template_value_new_string(description != NULL ? description : ""));
  philatelist_template_value_object_set_take(form, "is_public",
                                             philatelist_template_value_new_bool(is_public));
  philatelist_template_value_object_set_take(page, "form", form);
  philatelist_template_value_object_set_take(context, "page", page);

  return render_template_with_fallback("admin/collection_form.html.tpl",
                                       context,
                                       NULL,
                                       PHILATELIST_TEMPLATE_ESCAPE_HTML,
                                       "<!DOCTYPE html><html><body><form action=\"/admin/collections\" method=\"post\"></form></body></html>");
}

gchar *
philatelist_render_admin_collection_edit_form(const PhilatelistCollection *collection,
                                              const gchar *error_message,
                                              const gchar *csrf_token)
{
  gchar *form_action = NULL;
  PhilatelistTemplateValue *context = build_base_context("Edit Collection",
                                                         "编辑收藏",
                                                         "修改收藏信息。");
  PhilatelistTemplateValue *page = philatelist_template_value_new_object();
  PhilatelistTemplateValue *form = philatelist_template_value_new_object();

  form_action = g_strdup_printf("/admin/collections/%s/update",
                                collection != NULL && collection->slug != NULL ? collection->slug : "");
  philatelist_template_value_object_set_take(page, "title",
                                             philatelist_template_value_new_string("Edit Collection"));
  philatelist_template_value_object_set_take(page, "heading",
                                             philatelist_template_value_new_string("编辑收藏"));
  philatelist_template_value_object_set_take(page, "summary",
                                             philatelist_template_value_new_string("修改收藏信息。"));
  philatelist_template_value_object_set_take(page, "error_message",
                                             philatelist_template_value_new_string(error_message != NULL ? error_message : ""));
  philatelist_template_value_object_set_take(page, "csrf_token",
                                             philatelist_template_value_new_string(csrf_token != NULL ? csrf_token : ""));
  philatelist_template_value_object_set_take(page, "form_action",
                                             philatelist_template_value_new_string(form_action));
  philatelist_template_value_object_set_take(page, "submit_label",
                                             philatelist_template_value_new_string("保存修改"));
  philatelist_template_value_object_set_take(form, "slug",
                                             philatelist_template_value_new_string(collection != NULL ? collection->slug : ""));
  philatelist_template_value_object_set_take(form, "title",
                                             philatelist_template_value_new_string(collection != NULL ? collection->title : ""));
  philatelist_template_value_object_set_take(form, "description",
                                             philatelist_template_value_new_string(collection != NULL ? collection->description : ""));
  philatelist_template_value_object_set_take(form, "is_public",
                                             philatelist_template_value_new_bool(collection != NULL && collection->is_public));
  philatelist_template_value_object_set_take(page, "form", form);
  philatelist_template_value_object_set_take(context, "page", page);
  g_free(form_action);

  return render_template_with_fallback("admin/collection_form.html.tpl",
                                       context,
                                       NULL,
                                       PHILATELIST_TEMPLATE_ESCAPE_HTML,
                                       "<!DOCTYPE html><html><body><form method=\"post\"></form></body></html>");
}

gchar *
philatelist_render_admin_collection_history(const PhilatelistCollection *collection,
                                            const GPtrArray *revisions,
                                            const gchar *csrf_token)
{
  PhilatelistTemplateValue *context = build_base_context("Collection History",
                                                         "修订历史",
                                                         "查看并恢复旧版本。");
  PhilatelistTemplateValue *page = philatelist_template_value_new_object();

  philatelist_template_value_object_set_take(page, "title",
                                             philatelist_template_value_new_string("Collection History"));
  philatelist_template_value_object_set_take(page, "heading",
                                             philatelist_template_value_new_string("修订历史"));
  philatelist_template_value_object_set_take(page, "summary",
                                             philatelist_template_value_new_string("查看并恢复旧版本。"));
  philatelist_template_value_object_set_take(page, "csrf_token",
                                             philatelist_template_value_new_string(csrf_token != NULL ? csrf_token : ""));
  philatelist_template_value_object_set_take(context, "page", page);
  philatelist_template_value_object_set_take(context, "collection",
                                             build_collection_value(collection));
  philatelist_template_value_object_set_take(context, "revisions",
                                             build_collection_revision_list_value(revisions));

  return render_template_with_fallback("admin/collection_history.html.tpl",
                                       context,
                                       NULL,
                                       PHILATELIST_TEMPLATE_ESCAPE_HTML,
                                       "<!DOCTYPE html><html><body><h1>History</h1></body></html>");
}

gchar *
philatelist_render_admin_comments(const GPtrArray *comments,
                                  const gchar *csrf_token)
{
  PhilatelistTemplateValue *context = build_base_context("Comments",
                                                         "评论审核",
                                                         "审核待处理的评论。");
  PhilatelistTemplateValue *page = philatelist_template_value_new_object();

  philatelist_template_value_object_set_take(page, "csrf_token",
                                             philatelist_template_value_new_string(csrf_token != NULL ? csrf_token : ""));
  philatelist_template_value_object_set_take(context, "page", page);
  philatelist_template_value_object_set_take(context, "comments",
                                             build_comment_list_value(comments));

  return render_template_with_fallback("admin/comments.html.tpl",
                                       context,
                                       NULL,
                                       PHILATELIST_TEMPLATE_ESCAPE_HTML,
                                       "<!DOCTYPE html><html><body><h1>Comments</h1></body></html>");
}

gchar *
philatelist_render_admin_share_form(const PhilatelistCollection *collection,
                                    const gchar *error_message,
                                    const gchar *csrf_token)
{
  PhilatelistTemplateValue *context = build_base_context("New Share Link",
                                                         "创建分享链接",
                                                         "为收藏生成密码保护分享。");
  PhilatelistTemplateValue *page = philatelist_template_value_new_object();

  philatelist_template_value_object_set_take(page, "title",
                                             philatelist_template_value_new_string("New Share Link"));
  philatelist_template_value_object_set_take(page, "heading",
                                             philatelist_template_value_new_string("创建分享链接"));
  philatelist_template_value_object_set_take(page, "summary",
                                             philatelist_template_value_new_string("为收藏生成密码保护分享。"));
  philatelist_template_value_object_set_take(page, "error_message",
                                             philatelist_template_value_new_string(error_message != NULL ? error_message : ""));
  philatelist_template_value_object_set_take(page, "csrf_token",
                                             philatelist_template_value_new_string(csrf_token != NULL ? csrf_token : ""));
  philatelist_template_value_object_set_take(context, "page", page);
  philatelist_template_value_object_set_take(context, "collection",
                                             build_collection_value(collection));

  return render_template_with_fallback("admin/share_form.html.tpl",
                                       context,
                                       NULL,
                                       PHILATELIST_TEMPLATE_ESCAPE_HTML,
                                       "<!DOCTYPE html><html><body><form method=\"post\"></form></body></html>");
}

gchar *
philatelist_render_admin_share_created(const PhilatelistCollection *collection,
                                       const gchar *share_path)
{
  PhilatelistTemplateValue *context = build_base_context("Share Link Created",
                                                         "分享链接已创建",
                                                         "复制链接并发送给查看者。");
  PhilatelistTemplateValue *share = philatelist_template_value_new_object();

  philatelist_template_value_object_set_take(share, "path",
                                             philatelist_template_value_new_string(share_path != NULL ? share_path : ""));
  philatelist_template_value_object_set_take(context, "share", share);
  philatelist_template_value_object_set_take(context, "collection",
                                             build_collection_value(collection));

  return render_template_with_fallback("admin/share_created.html.tpl",
                                       context,
                                       NULL,
                                       PHILATELIST_TEMPLATE_ESCAPE_HTML,
                                       "<!DOCTYPE html><html><body><p>share created</p></body></html>");
}

gchar *
philatelist_render_admin_stamp_form(const PhilatelistCollection *collection,
                                    const gchar *error_message,
                                    const gchar *title,
                                    const gchar *description,
                                    const gchar *image_path,
                                    const gchar *csrf_token)
{
  PhilatelistTemplateValue *context = build_base_context("New Stamp",
                                                         "新建邮票",
                                                         "为收藏创建邮票。");
  PhilatelistTemplateValue *page = philatelist_template_value_new_object();
  PhilatelistTemplateValue *form = philatelist_template_value_new_object();

  philatelist_template_value_object_set_take(page, "title",
                                             philatelist_template_value_new_string("New Stamp"));
  philatelist_template_value_object_set_take(page, "heading",
                                             philatelist_template_value_new_string("新建邮票"));
  philatelist_template_value_object_set_take(page, "summary",
                                             philatelist_template_value_new_string("为收藏创建邮票。"));
  philatelist_template_value_object_set_take(page, "error_message",
                                             philatelist_template_value_new_string(error_message != NULL ? error_message : ""));
  philatelist_template_value_object_set_take(page, "csrf_token",
                                             philatelist_template_value_new_string(csrf_token != NULL ? csrf_token : ""));
  philatelist_template_value_object_set_take(form, "title",
                                             philatelist_template_value_new_string(title != NULL ? title : ""));
  philatelist_template_value_object_set_take(form, "description",
                                             philatelist_template_value_new_string(description != NULL ? description : ""));
  philatelist_template_value_object_set_take(form, "image_path",
                                             philatelist_template_value_new_string(image_path != NULL ? image_path : ""));
  philatelist_template_value_object_set_take(page, "form", form);
  philatelist_template_value_object_set_take(context, "page", page);
  philatelist_template_value_object_set_take(context, "collection",
                                             build_collection_value(collection));

  return render_template_with_fallback("admin/stamp_form.html.tpl",
                                       context,
                                       NULL,
                                       PHILATELIST_TEMPLATE_ESCAPE_HTML,
                                       "<!DOCTYPE html><html><body><form action=\"/admin/stamps\" method=\"post\"></form></body></html>");
}

gchar *
philatelist_render_admin_stamp_exif_form(const PhilatelistStamp *stamp,
                                         const gchar *csrf_token)
{
  PhilatelistTemplateValue *context = build_base_context("Edit EXIF",
                                                         "编辑 EXIF",
                                                         "编辑邮票的 EXIF 元数据。");
  PhilatelistTemplateValue *page = philatelist_template_value_new_object();
  PhilatelistTemplateValue *form = philatelist_template_value_new_object();

  philatelist_template_value_object_set_take(page, "title",
                                             philatelist_template_value_new_string("Edit EXIF"));
  philatelist_template_value_object_set_take(page, "heading",
                                             philatelist_template_value_new_string("编辑 EXIF"));
  philatelist_template_value_object_set_take(page, "summary",
                                             philatelist_template_value_new_string("编辑邮票的 EXIF 元数据。"));
  philatelist_template_value_object_set_take(page, "csrf_token",
                                             philatelist_template_value_new_string(csrf_token != NULL ? csrf_token : ""));
  /* GPS 经纬度默认不进公开 stamp value（build_stamp_value 故意排除，§4.5），此处单独注入
   * page.form 供管理员表单预填——该表单仅经管理员会话可达，故 GPS 可见。其余 EXIF 字段
   * 一并走 page.form 以回填当前值。 */
  philatelist_template_value_object_set_take(form, "exif_taken_at",
                                             philatelist_template_value_new_string(stamp != NULL && stamp->exif_taken_at != NULL ? stamp->exif_taken_at : ""));
  philatelist_template_value_object_set_take(form, "exif_camera_make",
                                             philatelist_template_value_new_string(stamp != NULL && stamp->exif_camera_make != NULL ? stamp->exif_camera_make : ""));
  philatelist_template_value_object_set_take(form, "exif_camera_model",
                                             philatelist_template_value_new_string(stamp != NULL && stamp->exif_camera_model != NULL ? stamp->exif_camera_model : ""));
  philatelist_template_value_object_set_take(form, "exif_gps_latitude",
                                             philatelist_template_value_new_string(stamp != NULL && stamp->exif_gps_latitude != NULL ? stamp->exif_gps_latitude : ""));
  philatelist_template_value_object_set_take(form, "exif_gps_longitude",
                                             philatelist_template_value_new_string(stamp != NULL && stamp->exif_gps_longitude != NULL ? stamp->exif_gps_longitude : ""));
  philatelist_template_value_object_set_take(page, "form", form);
  philatelist_template_value_object_set_take(context, "page", page);
  philatelist_template_value_object_set_take(context, "stamp",
                                             build_stamp_value(stamp));

  return render_template_with_fallback("admin/stamp_exif_form.html.tpl",
                                       context,
                                       NULL,
                                       PHILATELIST_TEMPLATE_ESCAPE_HTML,
                                       "<!DOCTYPE html><html><body><form method=\"post\"></form></body></html>");
}

gchar *
philatelist_render_admin_tag_form(const PhilatelistStamp *stamp,
                                  const gchar *error_message,
                                  const gchar *category,
                                  const gchar *value,
                                  const gchar *csrf_token)
{
  PhilatelistTemplateValue *context = build_base_context("New Tag",
                                                         "新建标签",
                                                         "为邮票添加标签。");
  PhilatelistTemplateValue *page = philatelist_template_value_new_object();
  PhilatelistTemplateValue *form = philatelist_template_value_new_object();

  philatelist_template_value_object_set_take(page, "title",
                                             philatelist_template_value_new_string("New Tag"));
  philatelist_template_value_object_set_take(page, "heading",
                                             philatelist_template_value_new_string("新建标签"));
  philatelist_template_value_object_set_take(page, "summary",
                                             philatelist_template_value_new_string("为邮票添加标签。"));
  philatelist_template_value_object_set_take(page, "error_message",
                                             philatelist_template_value_new_string(error_message != NULL ? error_message : ""));
  philatelist_template_value_object_set_take(page, "csrf_token",
                                             philatelist_template_value_new_string(csrf_token != NULL ? csrf_token : ""));
  philatelist_template_value_object_set_take(form, "category",
                                             philatelist_template_value_new_string(category != NULL ? category : ""));
  philatelist_template_value_object_set_take(form, "value",
                                             philatelist_template_value_new_string(value != NULL ? value : ""));
  philatelist_template_value_object_set_take(page, "form", form);
  philatelist_template_value_object_set_take(context, "page", page);
  philatelist_template_value_object_set_take(context, "stamp",
                                             build_stamp_value(stamp));

  return render_template_with_fallback("admin/tag_form.html.tpl",
                                       context,
                                       NULL,
                                       PHILATELIST_TEMPLATE_ESCAPE_HTML,
                                       "<!DOCTYPE html><html><body><form method=\"post\"></form></body></html>");
}

gchar *
philatelist_render_tag_listing(const GPtrArray *tags)
{
  PhilatelistTemplateValue *context = build_base_context("Tags",
                                                         "标签",
                                                         "浏览标签列表。");
  philatelist_template_value_object_set_take(context, "tags",
                                             build_tag_list_value(tags));

  return render_template_with_fallback("public/tags.html.tpl",
                                       context,
                                       NULL,
                                       PHILATELIST_TEMPLATE_ESCAPE_HTML,
                                       "<!DOCTYPE html><html><body><h1>Tags</h1></body></html>");
}

gchar *
philatelist_render_tag_detail(const PhilatelistTag *tag,
                              const GPtrArray *stamps)
{
  PhilatelistTemplateValue *context = build_base_context("Tag",
                                                         "标签",
                                                         "标签关联内容。");
  philatelist_template_value_object_set_take(context, "tag",
                                             build_tag_value(tag));
  philatelist_template_value_object_set_take(context, "stamps",
                                             build_stamp_list_value(stamps));

  return render_template_with_fallback("public/tag.html.tpl",
                                       context,
                                       NULL,
                                       PHILATELIST_TEMPLATE_ESCAPE_HTML,
                                       "<!DOCTYPE html><html><body><h1>Tag</h1></body></html>");
}

gchar *
philatelist_render_gemini_homepage(void)
{
  GPtrArray *collections = build_sample_collections();
  PhilatelistTemplateValue *context = build_base_context("Philatelist",
                                                         "公开收藏",
                                                         "浏览公开收藏。");
  gchar *gemtext = NULL;

  philatelist_template_value_object_set_take(context, "collections",
                                             build_collection_list_value(collections));
  gemtext = render_template_with_fallback("public/home.gmi.tpl",
                                          context,
                                          "public-home-gmi",
                                          PHILATELIST_TEMPLATE_ESCAPE_GEMTEXT,
                                          "# Philatelist\n=> /collections 浏览公开收藏\n");

  g_ptr_array_unref(collections);
  return gemtext;
}

gchar *
philatelist_render_gemini_collection_listing(void)
{
  GPtrArray *collections = build_sample_collections();
  gchar *gemtext = philatelist_render_gemini_collection_listing_with_items(collections);

  g_ptr_array_unref(collections);
  return gemtext;
}

gchar *
philatelist_render_gemini_collection_listing_with_items(const GPtrArray *collections)
{
  PhilatelistTemplateValue *context = build_base_context("Collections",
                                                         "Collections",
                                                         "公开收藏列表。");
  philatelist_template_value_object_set_take(context, "collections",
                                             build_collection_list_value(collections));

  return render_template_with_fallback("public/collections.gmi.tpl",
                                       context,
                                       "public-collections-gmi",
                                       PHILATELIST_TEMPLATE_ESCAPE_GEMTEXT,
                                       "# Collections\n");
}

gchar *
philatelist_render_gemini_collection_detail(const PhilatelistCollection *collection)
{
  return philatelist_render_gemini_collection_detail_with_stamps(collection, NULL);
}

gchar *
philatelist_render_gemini_collection_detail_with_stamps(const PhilatelistCollection *collection,
                                                        const GPtrArray *stamps)
{
  PhilatelistTemplateValue *context = build_base_context(collection != NULL ? collection->title : "Collection",
                                                         collection != NULL ? collection->title : "Collection",
                                                         collection != NULL ? collection->description : "");
  philatelist_template_value_object_set_take(context, "collection",
                                             build_collection_value(collection));
  philatelist_template_value_object_set_take(context, "stamps",
                                             build_stamp_list_value(stamps));

  return render_template_with_fallback("public/collection.gmi.tpl",
                                       context,
                                       NULL,
                                       PHILATELIST_TEMPLATE_ESCAPE_GEMTEXT,
                                       "# Collection\n");
}

gchar *
philatelist_render_stamp_detail(const PhilatelistCollection *collection,
                                const PhilatelistStamp *stamp,
                                const GPtrArray *comments)
{
  PhilatelistTemplateValue *context = build_base_context(stamp != NULL ? stamp->title : "Stamp",
                                                         stamp != NULL ? stamp->title : "Stamp",
                                                         stamp != NULL ? stamp->description : "");
  philatelist_template_value_object_set_take(context, "collection",
                                             build_collection_value(collection));
  philatelist_template_value_object_set_take(context, "stamp",
                                             build_stamp_value(stamp));
  philatelist_template_value_object_set_take(context, "comments",
                                             build_comment_list_value(comments));
  {
    /* 外置的 UI 字符串按当前请求 locale 翻译后注入模板（§5.5）。 */
    PhilatelistTemplateValue *ui = philatelist_template_value_new_object();
    philatelist_template_value_object_set_take(ui, "nav_back_to_collection",
        philatelist_template_value_new_string(render_tr("nav.back_to_collection")));
    philatelist_template_value_object_set_take(ui, "comment_section",
        philatelist_template_value_new_string(render_tr("comment.section")));
    philatelist_template_value_object_set_take(context, "ui", ui);
  }

  return render_template_with_fallback("public/stamp.html.tpl",
                                       context,
                                       NULL,
                                       PHILATELIST_TEMPLATE_ESCAPE_HTML,
                                       "<!DOCTYPE html><html><body><h1>Stamp</h1></body></html>");
}

gchar *
philatelist_render_share_password_form(const gchar *share_path,
                                       const gchar *error_message)
{
  PhilatelistTemplateValue *context = build_base_context("Shared Collection",
                                                         "输入分享密码",
                                                         "输入密码以查看分享内容。");
  PhilatelistTemplateValue *share = philatelist_template_value_new_object();
  PhilatelistTemplateValue *page = philatelist_template_value_new_object();

  philatelist_template_value_object_set_take(page, "error_message",
                                             philatelist_template_value_new_string(error_message != NULL ? error_message : ""));
  philatelist_template_value_object_set_take(context, "page", page);
  philatelist_template_value_object_set_take(share, "path",
                                             philatelist_template_value_new_string(share_path != NULL ? share_path : ""));
  philatelist_template_value_object_set_take(context, "share", share);

  return render_template_with_fallback("public/share_password.html.tpl",
                                       context,
                                       NULL,
                                       PHILATELIST_TEMPLATE_ESCAPE_HTML,
                                       "<!DOCTYPE html><html><body><form method=\"post\"></form></body></html>");
}

gchar *
philatelist_render_shared_collection_detail(const PhilatelistCollection *collection,
                                            const GPtrArray *stamps)
{
  PhilatelistTemplateValue *context = build_base_context(collection != NULL ? collection->title : "Shared Collection",
                                                         collection != NULL ? collection->title : "Shared Collection",
                                                         collection != NULL ? collection->description : "");
  philatelist_template_value_object_set_take(context, "collection",
                                             build_collection_value(collection));
  philatelist_template_value_object_set_take(context, "stamps",
                                             build_stamp_list_value(stamps));

  return render_template_with_fallback("public/shared_collection.html.tpl",
                                       context,
                                       NULL,
                                       PHILATELIST_TEMPLATE_ESCAPE_HTML,
                                       "<!DOCTYPE html><html><body><h1>Shared Collection</h1></body></html>");
}

gchar *
philatelist_render_gemini_stamp_detail(const PhilatelistCollection *collection,
                                       const PhilatelistStamp *stamp)
{
  PhilatelistTemplateValue *context = build_base_context(stamp != NULL ? stamp->title : "Stamp",
                                                         stamp != NULL ? stamp->title : "Stamp",
                                                         stamp != NULL ? stamp->description : "");
  philatelist_template_value_object_set_take(context, "collection",
                                             build_collection_value(collection));
  philatelist_template_value_object_set_take(context, "stamp",
                                             build_stamp_value(stamp));

  return render_template_with_fallback("public/stamp.gmi.tpl",
                                       context,
                                       NULL,
                                       PHILATELIST_TEMPLATE_ESCAPE_GEMTEXT,
                                       "# Stamp\n");
}

gchar *
philatelist_render_gemini_tag_listing(const GPtrArray *tags)
{
  PhilatelistTemplateValue *context = build_base_context("Tags",
                                                         "Tags",
                                                         "Tag listing");
  philatelist_template_value_object_set_take(context, "tags",
                                             build_tag_list_value(tags));

  return render_template_with_fallback("public/tags.gmi.tpl",
                                       context,
                                       NULL,
                                       PHILATELIST_TEMPLATE_ESCAPE_GEMTEXT,
                                       "# Tags\n");
}

gchar *
philatelist_render_gemini_tag_detail(const PhilatelistTag *tag,
                                     const GPtrArray *stamps)
{
  PhilatelistTemplateValue *context = build_base_context("Tag",
                                                         "Tag",
                                                         "Tagged content");
  philatelist_template_value_object_set_take(context, "tag",
                                             build_tag_value(tag));
  philatelist_template_value_object_set_take(context, "stamps",
                                             build_stamp_list_value(stamps));

  return render_template_with_fallback("public/tag.gmi.tpl",
                                       context,
                                       NULL,
                                       PHILATELIST_TEMPLATE_ESCAPE_GEMTEXT,
                                       "# Tag\n");
}

gchar *
philatelist_render_search_results(const PhilatelistSearchResults *results)
{
  PhilatelistTemplateValue *context = build_base_context("Search",
                                                         "搜索结果",
                                                         "搜索结果。");
  PhilatelistTemplateValue *search = philatelist_template_value_new_object();

  philatelist_template_value_object_set_take(search, "query",
                                             philatelist_template_value_new_string(results != NULL ? results->query : ""));
  philatelist_template_value_object_set_take(context, "search", search);
  philatelist_template_value_object_set_take(context, "collections",
                                             build_collection_list_value(results != NULL ? results->collections : NULL));
  philatelist_template_value_object_set_take(context, "stamps",
                                             build_stamp_list_value(results != NULL ? results->stamps : NULL));

  /* 分页导航（§4.6/§7）：fallback HTML 内联输出上一页/下一页链接。 */
  {
    guint page = results != NULL ? results->page : 1;
    guint total_pages = results != NULL ? results->total_pages : 0;
    const gchar *q = results != NULL && results->query != NULL ? results->query : "";
    GString *nav = g_string_new("<nav class=\"pagination\" style=\"margin:1em 0\">");

    if (total_pages > 1) {
      if (page > 1) {
        g_string_append_printf(nav, "<a href=\"/search?q=%s&amp;page=%u\">上一页</a> ", q, page - 1);
      }
      g_string_append_printf(nav, "<span>第 %u / %u 页（共 %u 条）</span>",
                             page, total_pages, results != NULL ? results->total : 0);
      if (page < total_pages) {
        g_string_append_printf(nav, " <a href=\"/search?q=%s&amp;page=%u\">下一页</a>", q, page + 1);
      }
    }
    g_string_append(nav, "</nav>");

    {
      gchar *fallback = g_strdup_printf("<!DOCTYPE html><html><head><meta charset=\"utf-8\">"
                                        "<title>搜索：%s</title></head><body>"
                                        "<h1>搜索结果：%s</h1>"
                                        "<p>共 %u 条，第 %u/%u 页。</p>"
                                        "%s"
                                        "</body></html>",
                                        q, q,
                                        results != NULL ? results->total : 0,
                                        page, total_pages,
                                        nav->str);
      gchar *rendered = render_template_with_fallback("public/search.html.tpl",
                                                       context,
                                                       NULL,
                                                       PHILATELIST_TEMPLATE_ESCAPE_HTML,
                                                       fallback);
      g_string_free(nav, TRUE);
      g_free(fallback);
      return rendered;
    }
  }
}

gchar *
philatelist_render_gemini_search_results(const PhilatelistSearchResults *results)
{
  PhilatelistTemplateValue *context = build_base_context("Search",
                                                         "Search",
                                                         "Search results");
  PhilatelistTemplateValue *search = philatelist_template_value_new_object();

  philatelist_template_value_object_set_take(search, "query",
                                             philatelist_template_value_new_string(results != NULL ? results->query : ""));
  philatelist_template_value_object_set_take(context, "search", search);
  philatelist_template_value_object_set_take(context, "collections",
                                             build_collection_list_value(results != NULL ? results->collections : NULL));
  philatelist_template_value_object_set_take(context, "stamps",
                                             build_stamp_list_value(results != NULL ? results->stamps : NULL));

  return render_template_with_fallback("public/search.gmi.tpl",
                                       context,
                                       NULL,
                                       PHILATELIST_TEMPLATE_ESCAPE_GEMTEXT,
                                       "# Search\n");
}

gchar *
philatelist_render_gemini_stamp_listing(void)
{
  PhilatelistTemplateValue *context = build_base_context("Stamps",
                                                         "Stamps",
                                                         "单枚邮票展示即将提供。");

  return render_template_with_fallback("public/stamps.gmi.tpl",
                                       context,
                                       "public-stamps-gmi",
                                       PHILATELIST_TEMPLATE_ESCAPE_GEMTEXT,
                                       "# Stamps\n单枚邮票展示即将提供。\n");
}

gchar *
philatelist_render_error_page(guint status_code, const gchar *title, const gchar *message)
{
  PhilatelistRenderer *r = renderer_ensure_default();
  if (r->new_engine) {
    GHashTable *ctx = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, (GDestroyNotify)tmpl_value_free);
    g_hash_table_insert(ctx, g_strdup("title"), tmpl_value_new_str(title));
    g_hash_table_insert(ctx, g_strdup("message"), tmpl_value_new_str(message ? message : ""));
    GError *error = NULL;
    gchar *output = tmpl_engine_render(r->new_engine, "error-page", ctx, &error);
    g_hash_table_unref(ctx);
    if (output) return output;
    if (error) g_clear_error(&error);
  }
  return g_strdup_printf("<html><body><h1>%s</h1></body></html>", title);
}

/* 管理界面备份页（§9.1）：显示 backup.enabled 开关状态与备份目录，
 * 并在启用时提供「立即备份」表单（POST /admin/backup，带 CSRF token）。
 * message/success 用于回显上一次备份操作的结果（NULL 表示无回显）。 */
gchar *
philatelist_render_admin_backup(gboolean backup_enabled,
                                const gchar *backup_dir,
                                const gchar *message,
                                gboolean success,
                                const gchar *csrf_token)
{
  PhilatelistTemplateValue *context = build_base_context("Backup",
                                                         "备份",
                                                         "管理数据备份。");
  PhilatelistTemplateValue *page = philatelist_template_value_new_object();
  PhilatelistTemplateValue *form = philatelist_template_value_new_object();

  philatelist_template_value_object_set_take(page, "title",
                                             philatelist_template_value_new_string("Backup"));
  philatelist_template_value_object_set_take(page, "heading",
                                             philatelist_template_value_new_string("备份"));
  philatelist_template_value_object_set_take(page, "summary",
                                             philatelist_template_value_new_string("管理数据备份。"));
  philatelist_template_value_object_set_take(page, "backup_enabled",
                                             philatelist_template_value_new_bool(backup_enabled));
  philatelist_template_value_object_set_take(page, "backup_dir",
                                             philatelist_template_value_new_string(backup_dir != NULL ? backup_dir : ""));
  philatelist_template_value_object_set_take(page, "message",
                                             philatelist_template_value_new_string(message != NULL ? message : ""));
  philatelist_template_value_object_set_take(page, "success",
                                             philatelist_template_value_new_bool(success));
  philatelist_template_value_object_set_take(page, "csrf_token",
                                             philatelist_template_value_new_string(csrf_token != NULL ? csrf_token : ""));
  philatelist_template_value_object_set_take(form, "action",
                                             philatelist_template_value_new_string("/admin/backup"));
  philatelist_template_value_object_set_take(page, "form", form);
  philatelist_template_value_object_set_take(context, "page", page);

  return render_template_with_fallback("admin/backup.html.tpl",
                                       context,
                                       NULL,
                                       PHILATELIST_TEMPLATE_ESCAPE_HTML,
                                       "<!DOCTYPE html><html><body><h1>备份</h1></body></html>");
}
