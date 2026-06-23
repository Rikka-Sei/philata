#include "philata/comment.h"
#include "philata/i18n.h"
#include "philata/render.h"
#include "philata/template.h"
#include "philata/share.h"

typedef struct {
  PhilataTemplateEngine *engine;
} PhilataRenderer;

static GMutex renderer_lock;
static PhilataRenderer *global_renderer = NULL;

/* i18n：全局只读翻译目录（应用启动注入）+ 每线程当前请求 locale（HTTP 工作线程
 * 每请求设置）。如此既线程安全又支持 per-request 语言，无需全局 setlocale（§5.5）。 */
static PhilataI18n *render_i18n = NULL;       /* 当前生效目录（注入或 configure 加载） */
static PhilataI18n *render_owned_i18n = NULL; /* configure 加载、render 拥有并负责释放 */
static GPrivate render_locale_private = G_PRIVATE_INIT(g_free);

void
philata_render_set_i18n(PhilataI18n *i18n)
{
  render_i18n = i18n;
}

void
philata_render_set_request_locale(const gchar *locale)
{
  g_private_replace(&render_locale_private, locale != NULL ? g_strdup(locale) : NULL);
}

/* 当前请求是否已认证（管理员）：HTTP 工作线程每请求设置，导航据此切换「管理登录/管理面板」。 */
static GPrivate render_auth_private = G_PRIVATE_INIT(NULL);

void
philata_render_set_request_authenticated(gboolean authenticated)
{
  g_private_set(&render_auth_private, GINT_TO_POINTER(authenticated ? 1 : 0));
}

static gboolean
render_request_authenticated(void)
{
  return GPOINTER_TO_INT(g_private_get(&render_auth_private)) != 0;
}

/* 翻译 UI 键：用注入的全局目录 + 本线程当前请求 locale；未配置则原样返回键名。 */
static const gchar *
render_tr(const gchar *key)
{
  if (render_i18n == NULL) {
    return key;
  }
  return philata_i18n_translate(render_i18n, g_private_get(&render_locale_private), key);
}

void
philata_render_apply_request_locale(const gchar *accept_language)
{
  if (render_i18n != NULL) {
    gchar *locale = philata_i18n_negotiate_locale(render_i18n, accept_language);
    philata_render_set_request_locale(locale);
    g_free(locale);
  } else {
    philata_render_set_request_locale(NULL);
  }
}

/* 站点品牌（标题/图标）：从数据库 site_settings 注入的全局缓存，避免引擎硬编码品牌名。
 * 启动时由 app 加载、管理页保存后刷新；读多写少，用互斥量保护跨线程访问（§3 可配置化）。 */
static GMutex render_branding_lock;
static gchar *render_site_title = NULL;
static gchar *render_site_icon = NULL;

void
philata_render_set_branding(const gchar *title, const gchar *icon)
{
  g_mutex_lock(&render_branding_lock);
  g_free(render_site_title);
  g_free(render_site_icon);
  render_site_title = (title != NULL && title[0] != '\0') ? g_strdup(title) : NULL;
  render_site_icon = (icon != NULL && icon[0] != '\0') ? g_strdup(icon) : NULL;
  g_mutex_unlock(&render_branding_lock);
}

/* 返回新分配的当前站点标题；未配置时回退到项目缺省名 "philata"。 */
static gchar *
render_site_title_dup(void)
{
  gchar *out = NULL;
  g_mutex_lock(&render_branding_lock);
  out = g_strdup(render_site_title != NULL ? render_site_title : "philata");
  g_mutex_unlock(&render_branding_lock);
  return out;
}

/* 返回新分配的当前站点图标路径（storage 相对路径）；未配置时为空串。 */
static gchar *
render_site_icon_dup(void)
{
  gchar *out = NULL;
  g_mutex_lock(&render_branding_lock);
  out = g_strdup(render_site_icon != NULL ? render_site_icon : "");
  g_mutex_unlock(&render_branding_lock);
  return out;
}

static PhilataRenderer *
renderer_new_from_config(const PhilataConfig *config,
                         GError **error)
{
  PhilataTemplateConfig template_config;
  PhilataRenderer *renderer = NULL;

  philata_template_config_init_defaults(&template_config);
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

  renderer = g_new0(PhilataRenderer, 1);
  renderer->engine = philata_template_engine_new(&template_config, error);
  philata_template_config_clear(&template_config);

  if (renderer->engine == NULL) {
    g_free(renderer);
    return NULL;
  }

  return renderer;
}

static void
renderer_free(PhilataRenderer *renderer)
{
  if (renderer == NULL) {
    return;
  }

  philata_template_engine_free(renderer->engine);
  g_free(renderer);
}

static PhilataRenderer *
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
  }
  g_mutex_unlock(&renderer_lock);

  return global_renderer;
}

static PhilataTemplateValue *
build_nav_items(void)
{
  PhilataTemplateValue *items = philata_template_value_new_list();
  PhilataTemplateValue *item = NULL;

  item = philata_template_value_new_object();
  philata_template_value_object_set_take(item, "href",
                                             philata_template_value_new_string("/"));
  philata_template_value_object_set_take(item, "label",
                                             philata_template_value_new_string(render_tr("nav.home")));
  philata_template_value_list_append_take(items, item);

  item = philata_template_value_new_object();
  philata_template_value_object_set_take(item, "href",
                                             philata_template_value_new_string("/collections"));
  philata_template_value_object_set_take(item, "label",
                                             philata_template_value_new_string(render_tr("nav.collections")));
  philata_template_value_list_append_take(items, item);

  item = philata_template_value_new_object();
  if (render_request_authenticated()) {
    philata_template_value_object_set_take(item, "href",
                                               philata_template_value_new_string("/admin"));
    philata_template_value_object_set_take(item, "label",
                                               philata_template_value_new_string(render_tr("nav.admin_panel")));
  } else {
    philata_template_value_object_set_take(item, "href",
                                               philata_template_value_new_string("/admin/login"));
    philata_template_value_object_set_take(item, "label",
                                               philata_template_value_new_string(render_tr("nav.admin_login")));
  }
  philata_template_value_list_append_take(items, item);

  return items;
}

static PhilataTemplateValue *
build_base_context(const gchar *title,
                   const gchar *heading,
                   const gchar *summary)
{
  PhilataTemplateValue *root = philata_template_value_new_object();
  PhilataTemplateValue *site = philata_template_value_new_object();
  PhilataTemplateValue *page = philata_template_value_new_object();

  {
    gchar *site_title = render_site_title_dup();
    gchar *site_icon = render_site_icon_dup();
    philata_template_value_object_set_take(site, "title",
                                           philata_template_value_new_string(site_title));
    philata_template_value_object_set_take(site, "icon",
                                           philata_template_value_new_string(site_icon));
    g_free(site_title);
    g_free(site_icon);
  }
  philata_template_value_object_set_take(root, "site", site);
  philata_template_value_object_set_take(root, "nav_items", build_nav_items());

  philata_template_value_object_set_take(page, "title",
                                             philata_template_value_new_string(title));
  philata_template_value_object_set_take(page, "heading",
                                             philata_template_value_new_string(heading));
  philata_template_value_object_set_take(page, "summary",
                                             philata_template_value_new_string(summary));
  philata_template_value_object_set_take(root, "page", page);

  return root;
}

static PhilataTemplateValue *
build_base_context_with_page(const gchar *title,
                             const gchar *heading,
                             const gchar *summary,
                             PhilataTemplateValue **page_out)
{
  PhilataTemplateValue *root = philata_template_value_new_object();
  PhilataTemplateValue *site = philata_template_value_new_object();
  PhilataTemplateValue *page = philata_template_value_new_object();

  {
    gchar *site_title = render_site_title_dup();
    gchar *site_icon = render_site_icon_dup();
    philata_template_value_object_set_take(site, "title",
                                           philata_template_value_new_string(site_title));
    philata_template_value_object_set_take(site, "icon",
                                           philata_template_value_new_string(site_icon));
    g_free(site_title);
    g_free(site_icon);
  }
  philata_template_value_object_set_take(root, "site", site);
  philata_template_value_object_set_take(root, "nav_items", build_nav_items());
  philata_template_value_object_set_take(page, "title",
                                             philata_template_value_new_string(title));
  philata_template_value_object_set_take(page, "heading",
                                             philata_template_value_new_string(heading));
  philata_template_value_object_set_take(page, "summary",
                                             philata_template_value_new_string(summary));
  philata_template_value_object_set_take(root, "page", page);

  if (page_out != NULL) {
    *page_out = page;
  }

  return root;
}

static PhilataTemplateValue *
build_collection_value(const PhilataCollection *collection)
{
  PhilataTemplateValue *value = philata_template_value_new_object();

  philata_template_value_object_set_take(value, "id",
                                             philata_template_value_new_int64(collection != NULL ? collection->id : 0));
  philata_template_value_object_set_take(value, "slug",
                                             philata_template_value_new_string(collection != NULL ? collection->slug : ""));
  philata_template_value_object_set_take(value, "title",
                                             philata_template_value_new_string(collection != NULL ? collection->title : ""));
  philata_template_value_object_set_take(value, "description",
                                             philata_template_value_new_string(collection != NULL ? collection->description : ""));
  philata_template_value_object_set_take(value, "is_public",
                                             philata_template_value_new_bool(collection != NULL && collection->is_public));

  return value;
}

static PhilataTemplateValue *
build_collection_list_value(const GPtrArray *collections)
{
  PhilataTemplateValue *list = philata_template_value_new_list();

  if (collections == NULL) {
    return list;
  }

  for (guint i = 0; i < collections->len; i++) {
    philata_template_value_list_append_take(list,
                                                build_collection_value(g_ptr_array_index((GPtrArray *) collections, i)));
  }

  return list;
}

static PhilataTemplateValue *
build_stamp_value(const PhilataStamp *stamp)
{
  PhilataTemplateValue *value = philata_template_value_new_object();

  philata_template_value_object_set_take(value, "id",
                                             philata_template_value_new_int64(stamp != NULL ? stamp->id : 0));
  philata_template_value_object_set_take(value, "collection_id",
                                             philata_template_value_new_int64(stamp != NULL ? stamp->collection_id : 0));
  philata_template_value_object_set_take(value, "title",
                                             philata_template_value_new_string(stamp != NULL ? stamp->title : ""));
  philata_template_value_object_set_take(value, "description",
                                             philata_template_value_new_string(stamp != NULL ? stamp->description : ""));
  philata_template_value_object_set_take(value, "image_path",
                                             philata_template_value_new_string(stamp != NULL ? stamp->image_path : ""));
  /* 非 GPS 的 EXIF 字段对公众可见；GPS 默认不放入公开上下文（§4.5）。 */
  philata_template_value_object_set_take(value, "exif_taken_at",
                                             philata_template_value_new_string(stamp != NULL && stamp->exif_taken_at != NULL ? stamp->exif_taken_at : ""));
  philata_template_value_object_set_take(value, "exif_camera_make",
                                             philata_template_value_new_string(stamp != NULL && stamp->exif_camera_make != NULL ? stamp->exif_camera_make : ""));
  philata_template_value_object_set_take(value, "exif_camera_model",
                                             philata_template_value_new_string(stamp != NULL && stamp->exif_camera_model != NULL ? stamp->exif_camera_model : ""));
  philata_template_value_object_set_take(value, "has_exif",
                                             philata_template_value_new_bool(
                                               stamp != NULL && (
                                                 (stamp->exif_taken_at != NULL && stamp->exif_taken_at[0] != '\0') ||
                                                 (stamp->exif_camera_make != NULL && stamp->exif_camera_make[0] != '\0') ||
                                                 (stamp->exif_camera_model != NULL && stamp->exif_camera_model[0] != '\0'))));

  return value;
}

static PhilataTemplateValue *
build_stamp_list_value(const GPtrArray *stamps)
{
  PhilataTemplateValue *list = philata_template_value_new_list();

  if (stamps == NULL) {
    return list;
  }

  for (guint i = 0; i < stamps->len; i++) {
    philata_template_value_list_append_take(list,
                                                build_stamp_value(g_ptr_array_index((GPtrArray *) stamps, i)));
  }

  return list;
}

static PhilataTemplateValue *
build_tag_value(const PhilataTag *tag)
{
  PhilataTemplateValue *value = philata_template_value_new_object();

  philata_template_value_object_set_take(value, "id",
                                             philata_template_value_new_int64(tag != NULL ? tag->id : 0));
  philata_template_value_object_set_take(value, "category",
                                             philata_template_value_new_string(tag != NULL ? tag->category : ""));
  philata_template_value_object_set_take(value, "value",
                                             philata_template_value_new_string(tag != NULL ? tag->value : ""));
  return value;
}

static PhilataTemplateValue *
build_tag_list_value(const GPtrArray *tags)
{
  PhilataTemplateValue *list = philata_template_value_new_list();

  if (tags == NULL) {
    return list;
  }

  for (guint i = 0; i < tags->len; i++) {
    philata_template_value_list_append_take(list,
                                                build_tag_value(g_ptr_array_index((GPtrArray *) tags, i)));
  }

  return list;
}

static PhilataTemplateValue *
build_comment_value(const PhilataComment *comment)
{
  PhilataTemplateValue *value = philata_template_value_new_object();

  philata_template_value_object_set_take(value, "id",
                                             philata_template_value_new_int64(comment != NULL ? comment->id : 0));
  philata_template_value_object_set_take(value, "author_name",
                                             philata_template_value_new_string(comment != NULL ? comment->author_name : ""));
  philata_template_value_object_set_take(value, "body",
                                             philata_template_value_new_string(comment != NULL ? comment->body : ""));
  philata_template_value_object_set_take(value, "created_at",
                                             philata_template_value_new_string(comment != NULL ? comment->created_at : ""));
  return value;
}

static PhilataTemplateValue *
build_comment_list_value(const GPtrArray *comments)
{
  PhilataTemplateValue *list = philata_template_value_new_list();

  if (comments == NULL) {
    return list;
  }

  for (guint i = 0; i < comments->len; i++) {
    philata_template_value_list_append_take(list,
                                                build_comment_value(g_ptr_array_index((GPtrArray *) comments, i)));
  }

  return list;
}

static PhilataTemplateValue *
build_collection_revision_value(const PhilataCollectionRevision *revision)
{
  PhilataTemplateValue *value = philata_template_value_new_object();

  philata_template_value_object_set_take(value, "id",
                                             philata_template_value_new_int64(revision != NULL ? revision->id : 0));
  philata_template_value_object_set_take(value, "slug",
                                             philata_template_value_new_string(revision != NULL ? revision->slug : ""));
  philata_template_value_object_set_take(value, "title",
                                             philata_template_value_new_string(revision != NULL ? revision->title : ""));
  philata_template_value_object_set_take(value, "description",
                                             philata_template_value_new_string(revision != NULL ? revision->description : ""));
  philata_template_value_object_set_take(value, "is_public",
                                             philata_template_value_new_bool(revision != NULL && revision->is_public));
  philata_template_value_object_set_take(value, "revision_action",
                                             philata_template_value_new_string(revision != NULL ? revision->revision_action : ""));
  philata_template_value_object_set_take(value, "recorded_at",
                                             philata_template_value_new_string(revision != NULL ? revision->recorded_at : ""));
  return value;
}

static PhilataTemplateValue *
build_collection_revision_list_value(const GPtrArray *revisions)
{
  PhilataTemplateValue *list = philata_template_value_new_list();

  if (revisions == NULL) {
    return list;
  }

  for (guint i = 0; i < revisions->len; i++) {
    philata_template_value_list_append_take(list,
                                                build_collection_revision_value(g_ptr_array_index((GPtrArray *) revisions, i)));
  }

  return list;
}

static GPtrArray *
build_sample_collections(void)
{
  GPtrArray *collections = g_ptr_array_new_with_free_func((GDestroyNotify) philata_collection_free);
  PhilataCollection *collection = g_new0(PhilataCollection, 1);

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
                              PhilataTemplateValue *context,
                              const gchar *cache_key,
                              PhilataTemplateEscapeMode escape_mode,
                              const gchar *fallback_output)
{
  PhilataRenderer *renderer = renderer_ensure_default();
  gchar *rendered = NULL;
  GError *error = NULL;

  if (renderer != NULL) {
    rendered = philata_template_engine_render(renderer->engine,
                                                  template_name, context, cache_key,
                                                  escape_mode, &error);
    if (rendered == NULL && error != NULL) {
      g_warning("template render failed for %s: %s", template_name, error->message);
      g_clear_error(&error);
    }
  }

  philata_template_value_free(context);
  if (rendered != NULL) return rendered;
  return g_strdup(fallback_output);
}

/* 渲染主题样式表：从 partials/theme.css.tpl 以「不转义」模式渲染，
 * 可被配置的 override 目录覆盖（§5.2 主题系统）。 */
gchar *
philata_render_theme_css(void)
{
  PhilataTemplateValue *context = philata_template_value_new_object();
  return render_template_with_fallback("partials/theme.css.tpl",
                                       context,
                                       "theme-css",
                                       PHILATA_TEMPLATE_ESCAPE_NONE,
                                       "body{font-family:Georgia,serif;color:#1b1b1a;background:#fbfaf7}");
}

gboolean
philata_render_configure(const PhilataConfig *config,
                             GError **error)
{
  PhilataRenderer *renderer = renderer_new_from_config(config, error);

  if (renderer == NULL) {
    return FALSE;
  }

  g_mutex_lock(&renderer_lock);
  renderer_free(global_renderer);
  global_renderer = renderer;
  g_mutex_unlock(&renderer_lock);

  /* 加载 UI 翻译目录（§5.5）；失败则降级为不翻译（显示键名），但不阻断启动。 */
  if (config != NULL && config->locale_dir != NULL && config->locale_dir[0] != '\0') {
    PhilataI18n *loaded = philata_i18n_new(config->locale_dir, "zh", NULL);
    if (loaded != NULL) {
      g_clear_pointer(&render_owned_i18n, philata_i18n_free);
      render_owned_i18n = loaded;
      render_i18n = loaded;
    }
  }
  return TRUE;
}

void
philata_render_shutdown(void)
{
  g_mutex_lock(&renderer_lock);
  renderer_free(global_renderer);
  global_renderer = NULL;
  if (render_i18n == render_owned_i18n) {
    render_i18n = NULL;
  }
  g_clear_pointer(&render_owned_i18n, philata_i18n_free);
  g_mutex_unlock(&renderer_lock);
}

gchar *
philata_render_public_homepage(void)
{
  GPtrArray *collections = build_sample_collections();
  gchar *html = philata_render_public_homepage_with_collections(collections, NULL);

  g_ptr_array_unref(collections);
  return html;
}

gchar *
philata_render_collection_listing(void)
{
  GPtrArray *collections = build_sample_collections();
  gchar *html = philata_render_collection_listing_with_items(collections);

  g_ptr_array_unref(collections);
  return html;
}

gchar *
philata_render_public_homepage_with_collections(const GPtrArray *collections,
                                                    const GPtrArray *tags)
{
  PhilataTemplateValue *context = build_base_context("公开收藏",
                                                         "公开收藏",
                                                         "浏览按主题整理的邮票收藏。");
  PhilataTemplateValue *page = philata_template_value_new_object();

  philata_template_value_object_set_take(page, "title",
                                             philata_template_value_new_string("公开收藏"));
  philata_template_value_object_set_take(page, "heading",
                                             philata_template_value_new_string("公开收藏"));
  philata_template_value_object_set_take(page, "summary",
                                             philata_template_value_new_string("浏览按主题整理的邮票收藏。"));
  philata_template_value_object_set_take(page, "show_collections_link",
                                             philata_template_value_new_bool(TRUE));
  philata_template_value_object_set_take(context, "page", page);
  philata_template_value_object_set_take(context, "collections",
                                             build_collection_list_value(collections));
  philata_template_value_object_set_take(context, "tags",
                                             build_tag_list_value(tags));

  return render_template_with_fallback("public/home.html.tpl",
                                       context,
                                       "public-home-html",
                                       PHILATA_TEMPLATE_ESCAPE_HTML,
                                       "<!DOCTYPE html><html><body><h1>公开收藏</h1><a href=\"/collections\">收藏</a></body></html>");
}

gchar *
philata_render_collection_listing_with_items(const GPtrArray *collections)
{
  PhilataTemplateValue *context = build_base_context("Collections",
                                                         "收藏列表",
                                                         "公开收藏列表。");
  philata_template_value_object_set_take(context, "collections",
                                             build_collection_list_value(collections));

  return render_template_with_fallback("public/collections.html.tpl",
                                       context,
                                       "public-collections-html",
                                       PHILATA_TEMPLATE_ESCAPE_HTML,
                                       "<!DOCTYPE html><html><body><h1>Collections</h1></body></html>");
}

gchar *
philata_render_collection_detail(const PhilataCollection *collection)
{
  return philata_render_collection_detail_with_stamps(collection, NULL);
}

gchar *
philata_render_collection_detail_with_stamps(const PhilataCollection *collection,
                                                 const GPtrArray *stamps)
{
  PhilataTemplateValue *context = build_base_context(collection != NULL ? collection->title : "Collection",
                                                         collection != NULL ? collection->title : "Collection",
                                                         collection != NULL ? collection->description : "");
  {
    PhilataTemplateValue *collection_value = build_collection_value(collection);
    philata_template_value_object_set_take(collection_value, "stamp_count",
                                               philata_template_value_new_int64(stamps != NULL ? (gint64) stamps->len : 0));
    philata_template_value_object_set_take(context, "collection", collection_value);
  }
  philata_template_value_object_set_take(context, "stamps",
                                             build_stamp_list_value(stamps));

  return render_template_with_fallback("public/collection.html.tpl",
                                       context,
                                       NULL,
                                       PHILATA_TEMPLATE_ESCAPE_HTML,
                                       "<!DOCTYPE html><html><body><h1>Collection</h1></body></html>");
}

gchar *
philata_render_admin_login(void)
{
  PhilataTemplateValue *context = build_base_context("Admin Login",
                                                         "管理登录",
                                                         "请输入管理员凭据。");

  return render_template_with_fallback("admin/login.html.tpl",
                                       context,
                                       NULL,
                                       PHILATA_TEMPLATE_ESCAPE_HTML,
                                       "<!DOCTYPE html><html><body><form action=\"/admin/login\" method=\"post\"></form></body></html>");
}

gchar *
philata_render_admin_dashboard(const GPtrArray *collections,
                                   const gchar *csrf_token)
{
  PhilataTemplateValue *page = NULL;
  PhilataTemplateValue *context = build_base_context_with_page("Admin",
                                                                   "管理面板",
                                                                   "管理收藏与内容。",
                                                                   &page);

  philata_template_value_object_set_take(page, "csrf_token",
                                             philata_template_value_new_string(csrf_token != NULL ? csrf_token : ""));
  philata_template_value_object_set_take(context, "collections",
                                             build_collection_list_value(collections));

  return render_template_with_fallback("admin/dashboard.html.tpl",
                                       context,
                                       NULL,
                                       PHILATA_TEMPLATE_ESCAPE_HTML,
                                       "<!DOCTYPE html><html><body><h1>Admin</h1></body></html>");
}

gchar *
philata_render_admin_collection_form(const gchar *error_message,
                                         const gchar *slug,
                                         const gchar *title,
                                         const gchar *description,
                                         gboolean is_public,
                                         const gchar *csrf_token)
{
  PhilataTemplateValue *context = build_base_context("New Collection",
                                                         "新建收藏",
                                                         "创建一个新的收藏。");
  PhilataTemplateValue *page = philata_template_value_new_object();
  PhilataTemplateValue *form = philata_template_value_new_object();

  philata_template_value_object_set_take(page, "title",
                                             philata_template_value_new_string("New Collection"));
  philata_template_value_object_set_take(page, "heading",
                                             philata_template_value_new_string("新建收藏"));
  philata_template_value_object_set_take(page, "summary",
                                             philata_template_value_new_string("创建一个新的收藏。"));
  philata_template_value_object_set_take(page, "error_message",
                                             philata_template_value_new_string(error_message != NULL ? error_message : ""));
  philata_template_value_object_set_take(page, "csrf_token",
                                             philata_template_value_new_string(csrf_token != NULL ? csrf_token : ""));
  philata_template_value_object_set_take(page, "form_action",
                                             philata_template_value_new_string("/admin/collections"));
  philata_template_value_object_set_take(page, "submit_label",
                                             philata_template_value_new_string("创建"));
  philata_template_value_object_set_take(form, "slug",
                                             philata_template_value_new_string(slug != NULL ? slug : ""));
  philata_template_value_object_set_take(form, "title",
                                             philata_template_value_new_string(title != NULL ? title : ""));
  philata_template_value_object_set_take(form, "description",
                                             philata_template_value_new_string(description != NULL ? description : ""));
  philata_template_value_object_set_take(form, "is_public",
                                             philata_template_value_new_bool(is_public));
  philata_template_value_object_set_take(page, "form", form);
  philata_template_value_object_set_take(context, "page", page);

  return render_template_with_fallback("admin/collection_form.html.tpl",
                                       context,
                                       NULL,
                                       PHILATA_TEMPLATE_ESCAPE_HTML,
                                       "<!DOCTYPE html><html><body><form action=\"/admin/collections\" method=\"post\"></form></body></html>");
}

gchar *
philata_render_admin_collection_edit_form(const PhilataCollection *collection,
                                              const GPtrArray *stamps,
                                              const gchar *error_message,
                                              const gchar *csrf_token)
{
  gchar *form_action = NULL;
  PhilataTemplateValue *context = build_base_context("Edit Collection",
                                                         "编辑收藏",
                                                         "修改收藏信息。");
  PhilataTemplateValue *page = philata_template_value_new_object();
  PhilataTemplateValue *form = philata_template_value_new_object();

  form_action = g_strdup_printf("/admin/collections/%s/update",
                                collection != NULL && collection->slug != NULL ? collection->slug : "");
  philata_template_value_object_set_take(page, "title",
                                             philata_template_value_new_string("Edit Collection"));
  philata_template_value_object_set_take(page, "heading",
                                             philata_template_value_new_string("编辑收藏"));
  philata_template_value_object_set_take(page, "summary",
                                             philata_template_value_new_string("修改收藏信息。"));
  philata_template_value_object_set_take(page, "error_message",
                                             philata_template_value_new_string(error_message != NULL ? error_message : ""));
  philata_template_value_object_set_take(page, "csrf_token",
                                             philata_template_value_new_string(csrf_token != NULL ? csrf_token : ""));
  philata_template_value_object_set_take(page, "form_action",
                                             philata_template_value_new_string(form_action));
  philata_template_value_object_set_take(page, "submit_label",
                                             philata_template_value_new_string("保存修改"));
  philata_template_value_object_set_take(form, "slug",
                                             philata_template_value_new_string(collection != NULL ? collection->slug : ""));
  philata_template_value_object_set_take(form, "title",
                                             philata_template_value_new_string(collection != NULL ? collection->title : ""));
  philata_template_value_object_set_take(form, "description",
                                             philata_template_value_new_string(collection != NULL ? collection->description : ""));
  philata_template_value_object_set_take(form, "is_public",
                                             philata_template_value_new_bool(collection != NULL && collection->is_public));
  philata_template_value_object_set_take(page, "slug",
                                             philata_template_value_new_string(collection != NULL && collection->slug != NULL ? collection->slug : ""));
  philata_template_value_object_set_take(page, "is_edit",
                                             philata_template_value_new_bool(TRUE));
  philata_template_value_object_set_take(page, "form", form);
  philata_template_value_object_set_take(context, "page", page);
  philata_template_value_object_set_take(context, "stamps", build_stamp_list_value(stamps));
  g_free(form_action);

  return render_template_with_fallback("admin/collection_form.html.tpl",
                                       context,
                                       NULL,
                                       PHILATA_TEMPLATE_ESCAPE_HTML,
                                       "<!DOCTYPE html><html><body><form method=\"post\"></form></body></html>");
}

gchar *
philata_render_admin_collection_history(const PhilataCollection *collection,
                                            const GPtrArray *revisions,
                                            const gchar *csrf_token)
{
  PhilataTemplateValue *context = build_base_context("Collection History",
                                                         "修订历史",
                                                         "查看并恢复旧版本。");
  PhilataTemplateValue *page = philata_template_value_new_object();

  philata_template_value_object_set_take(page, "title",
                                             philata_template_value_new_string("Collection History"));
  philata_template_value_object_set_take(page, "heading",
                                             philata_template_value_new_string("修订历史"));
  philata_template_value_object_set_take(page, "summary",
                                             philata_template_value_new_string("查看并恢复旧版本。"));
  philata_template_value_object_set_take(page, "csrf_token",
                                             philata_template_value_new_string(csrf_token != NULL ? csrf_token : ""));
  philata_template_value_object_set_take(context, "page", page);
  philata_template_value_object_set_take(context, "collection",
                                             build_collection_value(collection));
  philata_template_value_object_set_take(context, "revisions",
                                             build_collection_revision_list_value(revisions));

  return render_template_with_fallback("admin/collection_history.html.tpl",
                                       context,
                                       NULL,
                                       PHILATA_TEMPLATE_ESCAPE_HTML,
                                       "<!DOCTYPE html><html><body><h1>History</h1></body></html>");
}

gchar *
philata_render_admin_comments(const GPtrArray *comments,
                                  const gchar *csrf_token)
{
  PhilataTemplateValue *context = build_base_context("Comments",
                                                         "评论审核",
                                                         "审核待处理的评论。");
  PhilataTemplateValue *page = philata_template_value_new_object();

  philata_template_value_object_set_take(page, "csrf_token",
                                             philata_template_value_new_string(csrf_token != NULL ? csrf_token : ""));
  philata_template_value_object_set_take(context, "page", page);
  philata_template_value_object_set_take(context, "comments",
                                             build_comment_list_value(comments));

  return render_template_with_fallback("admin/comments.html.tpl",
                                       context,
                                       NULL,
                                       PHILATA_TEMPLATE_ESCAPE_HTML,
                                       "<!DOCTYPE html><html><body><h1>Comments</h1></body></html>");
}

gchar *
philata_render_admin_share_form(const PhilataCollection *collection,
                                    const gchar *error_message,
                                    const gchar *csrf_token)
{
  PhilataTemplateValue *context = build_base_context("New Share Link",
                                                         "创建分享链接",
                                                         "为收藏生成密码保护分享。");
  PhilataTemplateValue *page = philata_template_value_new_object();

  philata_template_value_object_set_take(page, "title",
                                             philata_template_value_new_string("New Share Link"));
  philata_template_value_object_set_take(page, "heading",
                                             philata_template_value_new_string("创建分享链接"));
  philata_template_value_object_set_take(page, "summary",
                                             philata_template_value_new_string("为收藏生成密码保护分享。"));
  philata_template_value_object_set_take(page, "error_message",
                                             philata_template_value_new_string(error_message != NULL ? error_message : ""));
  philata_template_value_object_set_take(page, "csrf_token",
                                             philata_template_value_new_string(csrf_token != NULL ? csrf_token : ""));
  philata_template_value_object_set_take(context, "page", page);
  philata_template_value_object_set_take(context, "collection",
                                             build_collection_value(collection));

  return render_template_with_fallback("admin/share_form.html.tpl",
                                       context,
                                       NULL,
                                       PHILATA_TEMPLATE_ESCAPE_HTML,
                                       "<!DOCTYPE html><html><body><form method=\"post\"></form></body></html>");
}

gchar *
philata_render_admin_share_created(const PhilataCollection *collection,
                                       const gchar *share_path)
{
  PhilataTemplateValue *context = build_base_context("Share Link Created",
                                                         "分享链接已创建",
                                                         "复制链接并发送给查看者。");
  PhilataTemplateValue *share = philata_template_value_new_object();

  philata_template_value_object_set_take(share, "path",
                                             philata_template_value_new_string(share_path != NULL ? share_path : ""));
  philata_template_value_object_set_take(context, "share", share);
  philata_template_value_object_set_take(context, "collection",
                                             build_collection_value(collection));

  return render_template_with_fallback("admin/share_created.html.tpl",
                                       context,
                                       NULL,
                                       PHILATA_TEMPLATE_ESCAPE_HTML,
                                       "<!DOCTYPE html><html><body><p>share created</p></body></html>");
}

/* 管理界面分享链接列表页：列出某收藏的分享链接 + 撤销按钮 + 创建入口。 */
gchar *
philata_render_admin_share_list(const gchar *collection_slug,
                                const GPtrArray *links,
                                const gchar *csrf_token)
{
  PhilataTemplateValue *context = build_base_context("分享链接", "分享链接", "管理此收藏的分享链接。");
  PhilataTemplateValue *page = philata_template_value_new_object();
  PhilataTemplateValue *list = philata_template_value_new_list();

  philata_template_value_object_set_take(page, "slug",
                                         philata_template_value_new_string(collection_slug != NULL ? collection_slug : ""));
  philata_template_value_object_set_take(page, "csrf_token",
                                         philata_template_value_new_string(csrf_token != NULL ? csrf_token : ""));
  philata_template_value_object_set_take(context, "page", page);

  if (links != NULL) {
    for (guint i = 0; i < links->len; i++) {
      PhilataShareLink *link = g_ptr_array_index(links, i);
      PhilataTemplateValue *item = philata_template_value_new_object();
      philata_template_value_object_set_take(item, "share_token",
                                             philata_template_value_new_string(link->share_token != NULL ? link->share_token : ""));
      philata_template_value_object_set_take(item, "expires_at",
                                             philata_template_value_new_string(link->expires_at != NULL ? link->expires_at : ""));
      philata_template_value_list_append_take(list, item);
    }
  }
  philata_template_value_object_set_take(context, "links", list);

  return render_template_with_fallback("admin/share_list.html.tpl",
                                       context,
                                       NULL,
                                       PHILATA_TEMPLATE_ESCAPE_HTML,
                                       "<!DOCTYPE html><html><body><h1>分享链接</h1></body></html>");
}

gchar *
philata_render_admin_stamp_form(const PhilataCollection *collection,
                                    const gchar *error_message,
                                    const gchar *title,
                                    const gchar *description,
                                    const gchar *image_path,
                                    const gchar *csrf_token)
{
  PhilataTemplateValue *context = build_base_context("New Stamp",
                                                         "新建邮票",
                                                         "为收藏创建邮票。");
  PhilataTemplateValue *page = philata_template_value_new_object();
  PhilataTemplateValue *form = philata_template_value_new_object();

  philata_template_value_object_set_take(page, "title",
                                             philata_template_value_new_string("New Stamp"));
  philata_template_value_object_set_take(page, "heading",
                                             philata_template_value_new_string("新建邮票"));
  philata_template_value_object_set_take(page, "summary",
                                             philata_template_value_new_string("为收藏创建邮票。"));
  philata_template_value_object_set_take(page, "error_message",
                                             philata_template_value_new_string(error_message != NULL ? error_message : ""));
  philata_template_value_object_set_take(page, "csrf_token",
                                             philata_template_value_new_string(csrf_token != NULL ? csrf_token : ""));
  philata_template_value_object_set_take(form, "title",
                                             philata_template_value_new_string(title != NULL ? title : ""));
  philata_template_value_object_set_take(form, "description",
                                             philata_template_value_new_string(description != NULL ? description : ""));
  philata_template_value_object_set_take(form, "image_path",
                                             philata_template_value_new_string(image_path != NULL ? image_path : ""));
  philata_template_value_object_set_take(page, "form", form);
  philata_template_value_object_set_take(context, "page", page);
  philata_template_value_object_set_take(context, "collection",
                                             build_collection_value(collection));

  return render_template_with_fallback("admin/stamp_form.html.tpl",
                                       context,
                                       NULL,
                                       PHILATA_TEMPLATE_ESCAPE_HTML,
                                       "<!DOCTYPE html><html><body><form action=\"/admin/stamps\" method=\"post\"></form></body></html>");
}

gchar *
philata_render_admin_stamp_exif_form(const PhilataStamp *stamp,
                                         const gchar *csrf_token)
{
  PhilataTemplateValue *context = build_base_context("Edit EXIF",
                                                         "编辑 EXIF",
                                                         "编辑邮票的 EXIF 元数据。");
  PhilataTemplateValue *page = philata_template_value_new_object();
  PhilataTemplateValue *form = philata_template_value_new_object();

  philata_template_value_object_set_take(page, "title",
                                             philata_template_value_new_string("Edit EXIF"));
  philata_template_value_object_set_take(page, "heading",
                                             philata_template_value_new_string("编辑 EXIF"));
  philata_template_value_object_set_take(page, "summary",
                                             philata_template_value_new_string("编辑邮票的 EXIF 元数据。"));
  philata_template_value_object_set_take(page, "csrf_token",
                                             philata_template_value_new_string(csrf_token != NULL ? csrf_token : ""));
  /* GPS 经纬度默认不进公开 stamp value（build_stamp_value 故意排除，§4.5），此处单独注入
   * page.form 供管理员表单预填——该表单仅经管理员会话可达，故 GPS 可见。其余 EXIF 字段
   * 一并走 page.form 以回填当前值。 */
  philata_template_value_object_set_take(form, "exif_taken_at",
                                             philata_template_value_new_string(stamp != NULL && stamp->exif_taken_at != NULL ? stamp->exif_taken_at : ""));
  philata_template_value_object_set_take(form, "exif_camera_make",
                                             philata_template_value_new_string(stamp != NULL && stamp->exif_camera_make != NULL ? stamp->exif_camera_make : ""));
  philata_template_value_object_set_take(form, "exif_camera_model",
                                             philata_template_value_new_string(stamp != NULL && stamp->exif_camera_model != NULL ? stamp->exif_camera_model : ""));
  philata_template_value_object_set_take(form, "exif_gps_latitude",
                                             philata_template_value_new_string(stamp != NULL && stamp->exif_gps_latitude != NULL ? stamp->exif_gps_latitude : ""));
  philata_template_value_object_set_take(form, "exif_gps_longitude",
                                             philata_template_value_new_string(stamp != NULL && stamp->exif_gps_longitude != NULL ? stamp->exif_gps_longitude : ""));
  philata_template_value_object_set_take(page, "form", form);
  philata_template_value_object_set_take(context, "page", page);
  philata_template_value_object_set_take(context, "stamp",
                                             build_stamp_value(stamp));

  return render_template_with_fallback("admin/stamp_exif_form.html.tpl",
                                       context,
                                       NULL,
                                       PHILATA_TEMPLATE_ESCAPE_HTML,
                                       "<!DOCTYPE html><html><body><form method=\"post\"></form></body></html>");
}

/* 管理界面邮票编辑页：标题/描述编辑 + 当前标签(可移除) + 加标签/EXIF/删除入口。 */
gchar *
philata_render_admin_stamp_edit_form(const PhilataStamp *stamp,
                                     const GPtrArray *tags,
                                     const gchar *csrf_token)
{
  PhilataTemplateValue *context = build_base_context("编辑邮票", "编辑邮票", "修改邮票标题、描述、标签与 EXIF。");
  PhilataTemplateValue *page = philata_template_value_new_object();
  PhilataTemplateValue *tag_list = philata_template_value_new_list();

  philata_template_value_object_set_take(page, "csrf_token",
                                         philata_template_value_new_string(csrf_token != NULL ? csrf_token : ""));
  philata_template_value_object_set_take(context, "page", page);
  philata_template_value_object_set_take(context, "stamp", build_stamp_value(stamp));

  if (tags != NULL) {
    for (guint i = 0; i < tags->len; i++) {
      PhilataTag *tag = g_ptr_array_index(tags, i);
      PhilataTemplateValue *item = philata_template_value_new_object();
      philata_template_value_object_set_take(item, "category",
                                             philata_template_value_new_string(tag->category != NULL ? tag->category : ""));
      philata_template_value_object_set_take(item, "value",
                                             philata_template_value_new_string(tag->value != NULL ? tag->value : ""));
      philata_template_value_list_append_take(tag_list, item);
    }
  }
  philata_template_value_object_set_take(context, "tags", tag_list);

  return render_template_with_fallback("admin/stamp_edit.html.tpl",
                                       context,
                                       NULL,
                                       PHILATA_TEMPLATE_ESCAPE_HTML,
                                       "<!DOCTYPE html><html><body><h1>编辑邮票</h1></body></html>");
}

gchar *
philata_render_admin_tag_form(const PhilataStamp *stamp,
                                  const gchar *error_message,
                                  const gchar *category,
                                  const gchar *value,
                                  const gchar *csrf_token)
{
  PhilataTemplateValue *context = build_base_context("New Tag",
                                                         "新建标签",
                                                         "为邮票添加标签。");
  PhilataTemplateValue *page = philata_template_value_new_object();
  PhilataTemplateValue *form = philata_template_value_new_object();

  philata_template_value_object_set_take(page, "title",
                                             philata_template_value_new_string("New Tag"));
  philata_template_value_object_set_take(page, "heading",
                                             philata_template_value_new_string("新建标签"));
  philata_template_value_object_set_take(page, "summary",
                                             philata_template_value_new_string("为邮票添加标签。"));
  philata_template_value_object_set_take(page, "error_message",
                                             philata_template_value_new_string(error_message != NULL ? error_message : ""));
  philata_template_value_object_set_take(page, "csrf_token",
                                             philata_template_value_new_string(csrf_token != NULL ? csrf_token : ""));
  philata_template_value_object_set_take(form, "category",
                                             philata_template_value_new_string(category != NULL ? category : ""));
  philata_template_value_object_set_take(form, "value",
                                             philata_template_value_new_string(value != NULL ? value : ""));
  philata_template_value_object_set_take(page, "form", form);
  philata_template_value_object_set_take(context, "page", page);
  philata_template_value_object_set_take(context, "stamp",
                                             build_stamp_value(stamp));

  return render_template_with_fallback("admin/tag_form.html.tpl",
                                       context,
                                       NULL,
                                       PHILATA_TEMPLATE_ESCAPE_HTML,
                                       "<!DOCTYPE html><html><body><form method=\"post\"></form></body></html>");
}

gchar *
philata_render_tag_listing(const GPtrArray *tags)
{
  PhilataTemplateValue *context = build_base_context("Tags",
                                                         "标签",
                                                         "浏览标签列表。");
  philata_template_value_object_set_take(context, "tags",
                                             build_tag_list_value(tags));

  return render_template_with_fallback("public/tags.html.tpl",
                                       context,
                                       NULL,
                                       PHILATA_TEMPLATE_ESCAPE_HTML,
                                       "<!DOCTYPE html><html><body><h1>Tags</h1></body></html>");
}

gchar *
philata_render_tag_detail(const PhilataTag *tag,
                              const GPtrArray *stamps)
{
  PhilataTemplateValue *context = build_base_context("Tag",
                                                         "标签",
                                                         "标签关联内容。");
  philata_template_value_object_set_take(context, "tag",
                                             build_tag_value(tag));
  philata_template_value_object_set_take(context, "stamps",
                                             build_stamp_list_value(stamps));

  return render_template_with_fallback("public/tag.html.tpl",
                                       context,
                                       NULL,
                                       PHILATA_TEMPLATE_ESCAPE_HTML,
                                       "<!DOCTYPE html><html><body><h1>Tag</h1></body></html>");
}

gchar *
philata_render_gemini_homepage(void)
{
  GPtrArray *collections = build_sample_collections();
  PhilataTemplateValue *context = build_base_context("公开收藏",
                                                         "公开收藏",
                                                         "浏览公开收藏。");
  gchar *gemtext = NULL;

  philata_template_value_object_set_take(context, "collections",
                                             build_collection_list_value(collections));
  gemtext = render_template_with_fallback("public/home.gmi.tpl",
                                          context,
                                          "public-home-gmi",
                                          PHILATA_TEMPLATE_ESCAPE_GEMTEXT,
                                          "# 公开收藏\n=> /collections 浏览公开收藏\n");

  g_ptr_array_unref(collections);
  return gemtext;
}

gchar *
philata_render_gemini_collection_listing(void)
{
  GPtrArray *collections = build_sample_collections();
  gchar *gemtext = philata_render_gemini_collection_listing_with_items(collections);

  g_ptr_array_unref(collections);
  return gemtext;
}

gchar *
philata_render_gemini_collection_listing_with_items(const GPtrArray *collections)
{
  PhilataTemplateValue *context = build_base_context("Collections",
                                                         "Collections",
                                                         "公开收藏列表。");
  philata_template_value_object_set_take(context, "collections",
                                             build_collection_list_value(collections));

  return render_template_with_fallback("public/collections.gmi.tpl",
                                       context,
                                       "public-collections-gmi",
                                       PHILATA_TEMPLATE_ESCAPE_GEMTEXT,
                                       "# Collections\n");
}

gchar *
philata_render_gemini_collection_detail(const PhilataCollection *collection)
{
  return philata_render_gemini_collection_detail_with_stamps(collection, NULL);
}

gchar *
philata_render_gemini_collection_detail_with_stamps(const PhilataCollection *collection,
                                                        const GPtrArray *stamps)
{
  PhilataTemplateValue *context = build_base_context(collection != NULL ? collection->title : "Collection",
                                                         collection != NULL ? collection->title : "Collection",
                                                         collection != NULL ? collection->description : "");
  {
    PhilataTemplateValue *collection_value = build_collection_value(collection);
    philata_template_value_object_set_take(collection_value, "stamp_count",
                                               philata_template_value_new_int64(stamps != NULL ? (gint64) stamps->len : 0));
    philata_template_value_object_set_take(context, "collection", collection_value);
  }
  philata_template_value_object_set_take(context, "stamps",
                                             build_stamp_list_value(stamps));

  return render_template_with_fallback("public/collection.gmi.tpl",
                                       context,
                                       NULL,
                                       PHILATA_TEMPLATE_ESCAPE_GEMTEXT,
                                       "# Collection\n");
}

gchar *
philata_render_stamp_detail(const PhilataCollection *collection,
                                const PhilataStamp *stamp,
                                const GPtrArray *comments)
{
  PhilataTemplateValue *context = build_base_context(stamp != NULL ? stamp->title : "Stamp",
                                                         stamp != NULL ? stamp->title : "Stamp",
                                                         stamp != NULL ? stamp->description : "");
  philata_template_value_object_set_take(context, "collection",
                                             build_collection_value(collection));
  philata_template_value_object_set_take(context, "stamp",
                                             build_stamp_value(stamp));
  philata_template_value_object_set_take(context, "comments",
                                             build_comment_list_value(comments));
  {
    /* 外置的 UI 字符串按当前请求 locale 翻译后注入模板（§5.5）。 */
    PhilataTemplateValue *ui = philata_template_value_new_object();
    philata_template_value_object_set_take(ui, "nav_back_to_collection",
        philata_template_value_new_string(render_tr("nav.back_to_collection")));
    philata_template_value_object_set_take(ui, "comment_section",
        philata_template_value_new_string(render_tr("comment.section")));
    philata_template_value_object_set_take(context, "ui", ui);
  }

  return render_template_with_fallback("public/stamp.html.tpl",
                                       context,
                                       NULL,
                                       PHILATA_TEMPLATE_ESCAPE_HTML,
                                       "<!DOCTYPE html><html><body><h1>Stamp</h1></body></html>");
}

gchar *
philata_render_share_password_form(const gchar *share_path,
                                       const gchar *error_message)
{
  PhilataTemplateValue *context = build_base_context("Shared Collection",
                                                         "输入分享密码",
                                                         "输入密码以查看分享内容。");
  PhilataTemplateValue *share = philata_template_value_new_object();
  PhilataTemplateValue *page = philata_template_value_new_object();

  philata_template_value_object_set_take(page, "error_message",
                                             philata_template_value_new_string(error_message != NULL ? error_message : ""));
  philata_template_value_object_set_take(context, "page", page);
  philata_template_value_object_set_take(share, "path",
                                             philata_template_value_new_string(share_path != NULL ? share_path : ""));
  philata_template_value_object_set_take(context, "share", share);

  return render_template_with_fallback("public/share_password.html.tpl",
                                       context,
                                       NULL,
                                       PHILATA_TEMPLATE_ESCAPE_HTML,
                                       "<!DOCTYPE html><html><body><form method=\"post\"></form></body></html>");
}

gchar *
philata_render_shared_collection_detail(const PhilataCollection *collection,
                                            const GPtrArray *stamps)
{
  PhilataTemplateValue *context = build_base_context(collection != NULL ? collection->title : "Shared Collection",
                                                         collection != NULL ? collection->title : "Shared Collection",
                                                         collection != NULL ? collection->description : "");
  philata_template_value_object_set_take(context, "collection",
                                             build_collection_value(collection));
  philata_template_value_object_set_take(context, "stamps",
                                             build_stamp_list_value(stamps));

  return render_template_with_fallback("public/shared_collection.html.tpl",
                                       context,
                                       NULL,
                                       PHILATA_TEMPLATE_ESCAPE_HTML,
                                       "<!DOCTYPE html><html><body><h1>Shared Collection</h1></body></html>");
}

gchar *
philata_render_gemini_stamp_detail(const PhilataCollection *collection,
                                       const PhilataStamp *stamp)
{
  PhilataTemplateValue *context = build_base_context(stamp != NULL ? stamp->title : "Stamp",
                                                         stamp != NULL ? stamp->title : "Stamp",
                                                         stamp != NULL ? stamp->description : "");
  philata_template_value_object_set_take(context, "collection",
                                             build_collection_value(collection));
  philata_template_value_object_set_take(context, "stamp",
                                             build_stamp_value(stamp));

  return render_template_with_fallback("public/stamp.gmi.tpl",
                                       context,
                                       NULL,
                                       PHILATA_TEMPLATE_ESCAPE_GEMTEXT,
                                       "# Stamp\n");
}

gchar *
philata_render_gemini_tag_listing(const GPtrArray *tags)
{
  PhilataTemplateValue *context = build_base_context("Tags",
                                                         "Tags",
                                                         "Tag listing");
  philata_template_value_object_set_take(context, "tags",
                                             build_tag_list_value(tags));

  return render_template_with_fallback("public/tags.gmi.tpl",
                                       context,
                                       NULL,
                                       PHILATA_TEMPLATE_ESCAPE_GEMTEXT,
                                       "# Tags\n");
}

gchar *
philata_render_gemini_tag_detail(const PhilataTag *tag,
                                     const GPtrArray *stamps)
{
  PhilataTemplateValue *context = build_base_context("Tag",
                                                         "Tag",
                                                         "Tagged content");
  philata_template_value_object_set_take(context, "tag",
                                             build_tag_value(tag));
  philata_template_value_object_set_take(context, "stamps",
                                             build_stamp_list_value(stamps));

  return render_template_with_fallback("public/tag.gmi.tpl",
                                       context,
                                       NULL,
                                       PHILATA_TEMPLATE_ESCAPE_GEMTEXT,
                                       "# Tag\n");
}

gchar *
philata_render_search_results(const PhilataSearchResults *results)
{
  PhilataTemplateValue *context = build_base_context("Search",
                                                         "搜索结果",
                                                         "搜索结果。");
  PhilataTemplateValue *search = philata_template_value_new_object();

  philata_template_value_object_set_take(search, "query",
                                             philata_template_value_new_string(results != NULL ? results->query : ""));
  philata_template_value_object_set_take(context, "search", search);
  philata_template_value_object_set_take(context, "collections",
                                             build_collection_list_value(results != NULL ? results->collections : NULL));
  philata_template_value_object_set_take(context, "stamps",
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
                                                       PHILATA_TEMPLATE_ESCAPE_HTML,
                                                       fallback);
      g_string_free(nav, TRUE);
      g_free(fallback);
      return rendered;
    }
  }
}

gchar *
philata_render_gemini_search_results(const PhilataSearchResults *results)
{
  PhilataTemplateValue *context = build_base_context("Search",
                                                         "Search",
                                                         "Search results");
  PhilataTemplateValue *search = philata_template_value_new_object();

  philata_template_value_object_set_take(search, "query",
                                             philata_template_value_new_string(results != NULL ? results->query : ""));
  philata_template_value_object_set_take(context, "search", search);
  philata_template_value_object_set_take(context, "collections",
                                             build_collection_list_value(results != NULL ? results->collections : NULL));
  philata_template_value_object_set_take(context, "stamps",
                                             build_stamp_list_value(results != NULL ? results->stamps : NULL));

  return render_template_with_fallback("public/search.gmi.tpl",
                                       context,
                                       NULL,
                                       PHILATA_TEMPLATE_ESCAPE_GEMTEXT,
                                       "# Search\n");
}

gchar *
philata_render_gemini_stamp_listing(void)
{
  PhilataTemplateValue *context = build_base_context("Stamps",
                                                         "Stamps",
                                                         "单枚邮票展示即将提供。");

  return render_template_with_fallback("public/stamps.gmi.tpl",
                                       context,
                                       "public-stamps-gmi",
                                       PHILATA_TEMPLATE_ESCAPE_GEMTEXT,
                                       "# Stamps\n单枚邮票展示即将提供。\n");
}

gchar *
philata_render_error_page(guint status_code, const gchar *title, const gchar *message)
{
  gchar *etitle = g_markup_escape_text(title ? title : "", -1);
  gchar *emessage = g_markup_escape_text(message ? message : "", -1);
  gchar *output = g_strdup_printf(
    "<!DOCTYPE html><html lang=\"zh-CN\"><head><meta charset=\"utf-8\">"
    "<title>%u %s</title></head><body><h1>%s</h1><p>%s</p></body></html>",
    status_code, etitle, etitle, emessage);
  g_free(etitle);
  g_free(emessage);
  return output;
}

/* 管理界面备份页（§9.1）：显示 backup.enabled 开关状态与备份目录，
 * 并在启用时提供「立即备份」表单（POST /admin/backup，带 CSRF token）。
 * message/success 用于回显上一次备份操作的结果（NULL 表示无回显）。 */
gchar *
philata_render_admin_backup(gboolean backup_enabled,
                                const gchar *backup_dir,
                                const gchar *message,
                                gboolean success,
                                const gchar *csrf_token)
{
  PhilataTemplateValue *context = build_base_context("Backup",
                                                         "备份",
                                                         "管理数据备份。");
  PhilataTemplateValue *page = philata_template_value_new_object();
  PhilataTemplateValue *form = philata_template_value_new_object();

  philata_template_value_object_set_take(page, "title",
                                             philata_template_value_new_string("Backup"));
  philata_template_value_object_set_take(page, "heading",
                                             philata_template_value_new_string("备份"));
  philata_template_value_object_set_take(page, "summary",
                                             philata_template_value_new_string("管理数据备份。"));
  philata_template_value_object_set_take(page, "backup_enabled",
                                             philata_template_value_new_bool(backup_enabled));
  philata_template_value_object_set_take(page, "backup_dir",
                                             philata_template_value_new_string(backup_dir != NULL ? backup_dir : ""));
  philata_template_value_object_set_take(page, "message",
                                             philata_template_value_new_string(message != NULL ? message : ""));
  philata_template_value_object_set_take(page, "success",
                                             philata_template_value_new_bool(success));
  philata_template_value_object_set_take(page, "csrf_token",
                                             philata_template_value_new_string(csrf_token != NULL ? csrf_token : ""));
  philata_template_value_object_set_take(form, "action",
                                             philata_template_value_new_string("/admin/backup"));
  philata_template_value_object_set_take(page, "form", form);
  philata_template_value_object_set_take(context, "page", page);

  return render_template_with_fallback("admin/backup.html.tpl",
                                       context,
                                       NULL,
                                       PHILATA_TEMPLATE_ESCAPE_HTML,
                                       "<!DOCTYPE html><html><body><h1>备份</h1></body></html>");
}

/* 管理界面站点设置页：编辑网站标题与图标（§3 可配置化）。
 * saved 用于回显保存成功；current_* 为当前值预填。 */
gchar *
philata_render_admin_settings(const gchar *error_message,
                              gboolean saved,
                              const gchar *current_title,
                              const gchar *current_icon,
                              const gchar *csrf_token)
{
  PhilataTemplateValue *context = build_base_context("站点设置", "站点设置", "配置网站标题与图标。");
  PhilataTemplateValue *settings = philata_template_value_new_object();

  philata_template_value_object_set_take(settings, "title",
                                         philata_template_value_new_string(current_title != NULL ? current_title : ""));
  philata_template_value_object_set_take(settings, "icon",
                                         philata_template_value_new_string(current_icon != NULL ? current_icon : ""));
  philata_template_value_object_set_take(context, "settings", settings);
  philata_template_value_object_set_take(context, "saved",
                                         philata_template_value_new_bool(saved));
  philata_template_value_object_set_take(context, "csrf_token",
                                         philata_template_value_new_string(csrf_token != NULL ? csrf_token : ""));
  if (error_message != NULL) {
    philata_template_value_object_set_take(context, "error_message",
                                           philata_template_value_new_string(error_message));
  }

  return render_template_with_fallback("admin/settings.html.tpl",
                                       context,
                                       NULL,
                                       PHILATA_TEMPLATE_ESCAPE_HTML,
                                       "<!DOCTYPE html><html><body><h1>站点设置</h1></body></html>");
}
