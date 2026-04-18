#include <glib.h>

#include "philatelist/render.h"

static void
test_escape_html_escapes_angle_brackets_and_ampersands(void)
{
  gchar *escaped = philatelist_render_escape_html("<stamp & sheet>");

  g_assert_cmpstr(escaped, ==, "&lt;stamp &amp; sheet&gt;");
  g_free(escaped);
}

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

int
main(int argc, char **argv)
{
  g_test_init(&argc, &argv, NULL);

  g_test_add_func("/render/escape-html/escapes-angle-brackets-and-ampersands",
                  test_escape_html_escapes_angle_brackets_and_ampersands);
  g_test_add_func("/render/public-homepage/contains-expected-navigation",
                  test_public_homepage_contains_expected_navigation);
  g_test_add_func("/render/admin-login/contains-post-form",
                  test_admin_login_contains_post_form);

  return g_test_run();
}
