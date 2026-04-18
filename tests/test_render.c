#include <glib.h>
#include <glib/gstdio.h>

#include "philatelist/config.h"
#include "philatelist/render.h"

static void
test_public_homepage_contains_expected_navigation(void)
{
  gchar *html = philatelist_render_public_homepage();

  g_assert_nonnull(g_strstr_len(html, -1, "<!DOCTYPE html>"));
  g_assert_nonnull(g_strstr_len(html, -1, "/collections"));
  g_assert_nonnull(g_strstr_len(html, -1, "Philatelist"));

  g_free(html);
}

static void
test_admin_login_contains_post_form(void)
{
  gchar *html = philatelist_render_admin_login();

  g_assert_nonnull(g_strstr_len(html, -1, "action=\"/admin/login\""));
  g_assert_nonnull(g_strstr_len(html, -1, "method=\"post\""));
  g_assert_nonnull(g_strstr_len(html, -1, "name=\"username\""));
  g_assert_nonnull(g_strstr_len(html, -1, "name=\"password\""));

  g_free(html);
}

static void
test_renderer_supports_external_override_templates(void)
{
  PhilatelistConfig config = { 0 };
  gchar *root_dir = g_dir_make_tmp("philatelist-render-override-XXXXXX", NULL);
  gchar *template_dir = NULL;
  gchar *template_path = NULL;
  gchar *html = NULL;
  GError *error = NULL;

  g_assert_nonnull(root_dir);
  template_dir = g_build_filename(root_dir, "public", NULL);
  g_assert_cmpint(g_mkdir_with_parents(template_dir, 0700), ==, 0);
  template_path = g_build_filename(template_dir, "home.html.tpl", NULL);
  g_assert_true(g_file_set_contents(template_path,
                                    "<!DOCTYPE html><html><body>Override Home</body></html>",
                                    -1,
                                    NULL));

  config.template_user_override_dir = g_strdup(root_dir);
  config.template_system_dirs = g_ptr_array_new_with_free_func(g_free);
  config.template_compiled_cache_enabled = TRUE;
  config.template_render_cache_enabled = TRUE;
  config.template_render_cache_entries = 64;
  config.template_render_cache_ttl_sec = 60;

  g_assert_true(philatelist_render_configure(&config, &error));
  g_assert_no_error(error);

  html = philatelist_render_public_homepage();
  g_assert_nonnull(g_strstr_len(html, -1, "Override Home"));

  g_free(html);
  philatelist_render_shutdown();
  g_assert_cmpint(g_remove(template_path), ==, 0);
  g_assert_cmpint(g_rmdir(template_dir), ==, 0);
  g_assert_cmpint(g_rmdir(root_dir), ==, 0);
  g_ptr_array_unref(config.template_system_dirs);
  g_free(config.template_user_override_dir);
  g_free(template_path);
  g_free(template_dir);
  g_free(root_dir);
}

int
main(int argc, char **argv)
{
  g_test_init(&argc, &argv, NULL);

  g_test_add_func("/render/public-homepage/contains-expected-navigation",
                  test_public_homepage_contains_expected_navigation);
  g_test_add_func("/render/admin-login/contains-post-form",
                  test_admin_login_contains_post_form);
  g_test_add_func("/render/public-homepage/supports-external-override-templates",
                  test_renderer_supports_external_override_templates);

  return g_test_run();
}
