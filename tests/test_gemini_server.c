#include <glib.h>

#include "philatelist/gemini_server.h"

static void
test_parses_absolute_gemini_uri_into_path(void)
{
  gchar *path = NULL;
  GError *error = NULL;

  g_assert_true(philatelist_gemini_parse_request("gemini://example.org/collections\r\n", &path, &error));
  g_assert_no_error(error);
  g_assert_cmpstr(path, ==, "/collections");

  g_free(path);
}

static void
test_rejects_non_gemini_scheme(void)
{
  gchar *path = NULL;
  GError *error = NULL;

  g_assert_false(philatelist_gemini_parse_request("https://example.org/\r\n", &path, &error));
  g_assert_error(error, PHILATELIST_GEMINI_ERROR, PHILATELIST_GEMINI_ERROR_INVALID_SCHEME);
  g_assert_null(path);

  g_clear_error(&error);
}

static void
test_dispatches_public_homepage(void)
{
  PhilatelistGeminiResponse response = { 0 };

  g_assert_true(philatelist_gemini_dispatch_path("/", &response));
  g_assert_cmpuint(response.status_code, ==, 20);
  g_assert_cmpstr(response.meta, ==, "text/gemini; charset=utf-8");
  g_assert_nonnull(g_strstr_len(response.body, -1, "# Philatelist"));

  philatelist_gemini_response_clear(&response);
}

static void
test_dispatches_unknown_path_as_not_found(void)
{
  PhilatelistGeminiResponse response = { 0 };

  g_assert_true(philatelist_gemini_dispatch_path("/admin", &response));
  g_assert_cmpuint(response.status_code, ==, 51);
  g_assert_cmpstr(response.meta, ==, "Not Found");

  philatelist_gemini_response_clear(&response);
}

int
main(int argc, char **argv)
{
  g_test_init(&argc, &argv, NULL);

  g_test_add_func("/gemini/parse/absolute-uri-into-path", test_parses_absolute_gemini_uri_into_path);
  g_test_add_func("/gemini/parse/rejects-non-gemini-scheme", test_rejects_non_gemini_scheme);
  g_test_add_func("/gemini/dispatch/public-homepage", test_dispatches_public_homepage);
  g_test_add_func("/gemini/dispatch/unknown-path-as-not-found", test_dispatches_unknown_path_as_not_found);

  return g_test_run();
}
