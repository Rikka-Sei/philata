#include <glib.h>

#include "http_internal.h"
#include "philatelist/routes.h"
#include "philatelist/session.h"

static void
test_public_http_paths_accept_public_endpoints(void)
{
  g_assert_true(philatelist_route_is_public_http_path("/"));
  g_assert_true(philatelist_route_is_public_http_path("/collections"));
  g_assert_true(philatelist_route_is_public_http_path("/collections/china-1897"));
  g_assert_true(philatelist_route_is_public_http_path("/stamps/42"));
  g_assert_true(philatelist_route_is_public_http_path("/tags"));
  g_assert_true(philatelist_route_is_public_http_path("/tags/region/china"));
  g_assert_true(philatelist_route_is_public_http_path("/search"));
  g_assert_true(philatelist_route_is_public_http_path("/search/china"));
}

static void
test_public_http_paths_reject_admin_endpoints(void)
{
  g_assert_false(philatelist_route_is_public_http_path("/admin"));
  g_assert_false(philatelist_route_is_public_http_path("/admin/login"));
}

static void
test_admin_http_paths_accept_admin_endpoints(void)
{
  g_assert_true(philatelist_route_is_admin_http_path("/admin"));
  g_assert_true(philatelist_route_is_admin_http_path("/admin/login"));
}

static void
test_admin_http_paths_reject_public_endpoints(void)
{
  g_assert_false(philatelist_route_is_admin_http_path("/"));
  g_assert_false(philatelist_route_is_admin_http_path("/collections"));
}

static void
test_admin_session_required_for_admin_post_routes(void)
{
  g_assert_true(philatelist_route_requires_admin_session_for_post("POST", "/admin"));
  g_assert_false(philatelist_route_requires_admin_session_for_post("POST", "/admin/login"));
  g_assert_false(philatelist_route_requires_admin_session_for_post("GET", "/admin/collections"));
  g_assert_false(philatelist_route_requires_admin_session_for_post("POST", "/share/token"));
}

static void
test_split_cookie_keeps_bare_session_token_without_csrf(void)
{
  gchar *session_token = NULL;
  gchar *csrf_token = NULL;
  GError *error = NULL;

  g_assert_true(philatelist_session_split_cookie_value("abcdef",
                                                       &session_token,
                                                       &csrf_token,
                                                       &error));
  g_assert_no_error(error);
  g_assert_cmpstr(session_token, ==, "abcdef");
  g_assert_null(csrf_token);

  g_free(session_token);
  g_free(csrf_token);
}

static void
test_split_cookie_preserves_independent_csrf_token(void)
{
  gchar *session_token = NULL;
  gchar *csrf_token = NULL;
  GError *error = NULL;

  g_assert_true(philatelist_session_split_cookie_value("abcdef.123456",
                                                       &session_token,
                                                       &csrf_token,
                                                       &error));
  g_assert_no_error(error);
  g_assert_cmpstr(session_token, ==, "abcdef");
  g_assert_cmpstr(csrf_token, ==, "123456");
  g_assert_cmpstr(session_token, !=, csrf_token);

  g_free(session_token);
  g_free(csrf_token);
}

static void
test_session_cookie_value_exposes_csrf_to_request_context(void)
{
  PhilatelistHttpRequest request = { 0 };

  request.cookies = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, g_free);

  g_hash_table_insert(request.cookies,
                      g_strdup("philatelist_session"),
                      g_strdup("abcdef.123456"));
  g_assert_cmpstr(request_cookie_value(&request, "philatelist_session"), ==, "123456");

  g_hash_table_replace(request.cookies,
                       g_strdup("philatelist_session"),
                       g_strdup("abcdef"));
  g_assert_null(request_cookie_value(&request, "philatelist_session"));

  g_hash_table_unref(request.cookies);
}

static void
test_csrf_match_uses_cookie_csrf_not_session_token(void)
{
  PhilatelistHttpRequest request = { 0 };

  request.form_fields = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, g_free);

  g_hash_table_insert(request.form_fields, g_strdup("csrf_token"), g_strdup("abcdef"));
  g_assert_false(request_csrf_token_matches_session(&request, "abcdef"));

  g_hash_table_replace(request.form_fields, g_strdup("csrf_token"), g_strdup("123456"));
  g_assert_true(request_csrf_token_matches_session(&request, "abcdef.123456"));

  g_hash_table_replace(request.form_fields, g_strdup("csrf_token"), g_strdup("abcdef"));
  g_assert_false(request_csrf_token_matches_session(&request, "abcdef.123456"));

  g_hash_table_unref(request.form_fields);
}

int
main(int argc, char **argv)
{
  g_test_init(&argc, &argv, NULL);

  g_test_add_func("/routes/public-http/accepts-public-endpoints", test_public_http_paths_accept_public_endpoints);
  g_test_add_func("/routes/public-http/rejects-admin-endpoints", test_public_http_paths_reject_admin_endpoints);
  g_test_add_func("/routes/admin-http/accepts-admin-endpoints", test_admin_http_paths_accept_admin_endpoints);
  g_test_add_func("/routes/admin-http/rejects-public-endpoints", test_admin_http_paths_reject_public_endpoints);
  g_test_add_func("/routes/admin-http/requires-admin-session-for-post", test_admin_session_required_for_admin_post_routes);
  g_test_add_func("/routes/session/split-cookie-keeps-bare-session-token-without-csrf",
                  test_split_cookie_keeps_bare_session_token_without_csrf);
  g_test_add_func("/routes/session/split-cookie-preserves-independent-csrf-token",
                  test_split_cookie_preserves_independent_csrf_token);
  g_test_add_func("/routes/session/session-cookie-value-exposes-csrf-to-request-context",
                  test_session_cookie_value_exposes_csrf_to_request_context);
  g_test_add_func("/routes/csrf/matches-cookie-csrf-not-session-token",
                  test_csrf_match_uses_cookie_csrf_not_session_token);

  return g_test_run();
}
