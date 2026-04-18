#include <glib.h>

#include "philatelist/routes.h"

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

int
main(int argc, char **argv)
{
  g_test_init(&argc, &argv, NULL);

  g_test_add_func("/routes/public-http/accepts-public-endpoints", test_public_http_paths_accept_public_endpoints);
  g_test_add_func("/routes/public-http/rejects-admin-endpoints", test_public_http_paths_reject_admin_endpoints);
  g_test_add_func("/routes/admin-http/accepts-admin-endpoints", test_admin_http_paths_accept_admin_endpoints);
  g_test_add_func("/routes/admin-http/rejects-public-endpoints", test_admin_http_paths_reject_public_endpoints);

  return g_test_run();
}
