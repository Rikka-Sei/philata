#include "philatelist/render.h"

#include "philatelist/template.h"

typedef struct {
  PhilatelistTemplateEngine *engine;
} PhilatelistRenderer;

static GMutex renderer_lock;
static PhilatelistRenderer *global_renderer = NULL;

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
                                             philatelist_template_value_new_string("首页"));
  philatelist_template_value_list_append_take(items, item);

  item = philatelist_template_value_new_object();
  philatelist_template_value_object_set_take(item, "href",
                                             philatelist_template_value_new_string("/collections"));
  philatelist_template_value_object_set_take(item, "label",
                                             philatelist_template_value_new_string("收藏"));
  philatelist_template_value_list_append_take(items, item);

  item = philatelist_template_value_new_object();
  philatelist_template_value_object_set_take(item, "href",
                                             philatelist_template_value_new_string("/admin/login"));
  philatelist_template_value_object_set_take(item, "label",
                                             philatelist_template_value_new_string("管理登录"));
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

  if (renderer != NULL) {
    rendered = philatelist_template_engine_render(renderer->engine,
                                                  template_name,
                                                  context,
                                                  cache_key,
                                                  escape_mode,
                                                  &error);
    if (rendered == NULL && error != NULL) {
      g_warning("template render failed for %s: %s", template_name, error->message);
      g_clear_error(&error);
    }
  }

  philatelist_template_value_free(context);

  if (rendered != NULL) {
    return rendered;
  }

  return g_strdup(fallback_output);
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
  return TRUE;
}

void
philatelist_render_shutdown(void)
{
  g_mutex_lock(&renderer_lock);
  renderer_free(global_renderer);
  global_renderer = NULL;
  g_mutex_unlock(&renderer_lock);
}

gchar *
philatelist_render_public_homepage(void)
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
  return render_template_with_fallback("public/home.html.tpl",
                                       context,
                                       "public-home-html",
                                       PHILATELIST_TEMPLATE_ESCAPE_HTML,
                                       "<!DOCTYPE html><html><body><h1>Philatelist</h1><a href=\"/collections\">收藏</a></body></html>");
}

gchar *
philatelist_render_collection_listing(void)
{
  PhilatelistTemplateValue *context = build_base_context("Collections",
                                                         "收藏列表",
                                                         "示例收藏将在这里显示。");
  PhilatelistTemplateValue *collections = philatelist_template_value_new_list();
  PhilatelistTemplateValue *item = philatelist_template_value_new_object();

  philatelist_template_value_object_set_take(item, "title",
                                             philatelist_template_value_new_string("示例收藏"));
  philatelist_template_value_object_set_take(item, "slug",
                                             philatelist_template_value_new_string("sample-collection"));
  philatelist_template_value_list_append_take(collections, item);
  philatelist_template_value_object_set_take(context, "collections", collections);

  return render_template_with_fallback("public/collections.html.tpl",
                                       context,
                                       "public-collections-html",
                                       PHILATELIST_TEMPLATE_ESCAPE_HTML,
                                       "<!DOCTYPE html><html><body><h1>Collections</h1></body></html>");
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
philatelist_render_gemini_homepage(void)
{
  PhilatelistTemplateValue *context = build_base_context("Philatelist",
                                                         "公开收藏",
                                                         "浏览公开收藏。");

  return render_template_with_fallback("public/home.gmi.tpl",
                                       context,
                                       "public-home-gmi",
                                       PHILATELIST_TEMPLATE_ESCAPE_GEMTEXT,
                                       "# Philatelist\n=> /collections 浏览公开收藏\n");
}

gchar *
philatelist_render_gemini_collection_listing(void)
{
  PhilatelistTemplateValue *context = build_base_context("Collections",
                                                         "Collections",
                                                         "公开收藏列表。");
  PhilatelistTemplateValue *collections = philatelist_template_value_new_list();
  PhilatelistTemplateValue *item = philatelist_template_value_new_object();

  philatelist_template_value_object_set_take(item, "title",
                                             philatelist_template_value_new_string("示例收藏"));
  philatelist_template_value_object_set_take(item, "slug",
                                             philatelist_template_value_new_string("sample-collection"));
  philatelist_template_value_list_append_take(collections, item);
  philatelist_template_value_object_set_take(context, "collections", collections);

  return render_template_with_fallback("public/collections.gmi.tpl",
                                       context,
                                       "public-collections-gmi",
                                       PHILATELIST_TEMPLATE_ESCAPE_GEMTEXT,
                                       "# Collections\n");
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
