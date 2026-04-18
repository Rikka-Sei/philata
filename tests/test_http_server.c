#include <glib.h>

#include "philatelist/http_server.h"

static void
test_dispatches_public_homepage(void)
{
  PhilatelistHttpResponse response = { 0 };

  g_assert_true(philatelist_http_dispatch_request("GET", "/", &response));
  g_assert_cmpuint(response.status_code, ==, 200);
  g_assert_cmpstr(response.content_type, ==, "text/html; charset=utf-8");
  g_assert_nonnull(g_strstr_len(response.body, -1, "Philatelist"));

  philatelist_http_response_clear(&response);
}

static void
test_dispatches_admin_login_form(void)
{
  PhilatelistHttpResponse response = { 0 };

  g_assert_true(philatelist_http_dispatch_request("GET", "/admin/login", &response));
  g_assert_cmpuint(response.status_code, ==, 200);
  g_assert_nonnull(g_strstr_len(response.body, -1, "action=\"/admin/login\""));

  philatelist_http_response_clear(&response);
}

static void
test_rejects_unimplemented_admin_login_post(void)
{
  PhilatelistHttpResponse response = { 0 };

  g_assert_true(philatelist_http_dispatch_request("POST", "/admin/login", &response));
  g_assert_cmpuint(response.status_code, ==, 501);
  g_assert_nonnull(g_strstr_len(response.body, -1, "Not Implemented"));

  philatelist_http_response_clear(&response);
}

static void
test_returns_not_found_for_unknown_paths(void)
{
  PhilatelistHttpResponse response = { 0 };

  g_assert_true(philatelist_http_dispatch_request("GET", "/nope", &response));
  g_assert_cmpuint(response.status_code, ==, 404);

  philatelist_http_response_clear(&response);
}

int
main(int argc, char **argv)
{
  g_test_init(&argc, &argv, NULL);

  g_test_add_func("/http/dispatch/public-homepage", test_dispatches_public_homepage);
  g_test_add_func("/http/dispatch/admin-login-form", test_dispatches_admin_login_form);
  g_test_add_func("/http/dispatch/rejects-unimplemented-admin-login-post",
                  test_rejects_unimplemented_admin_login_post);
  g_test_add_func("/http/dispatch/returns-not-found-for-unknown-paths",
                  test_returns_not_found_for_unknown_paths);

  return g_test_run();
}
