#include <glib.h>

#include "philatelist/input.h"

static void
test_normalize_trims_ascii_whitespace(void)
{
  gchar *normalized = NULL;
  GError *error = NULL;

  g_assert_true(philatelist_input_normalize("  stamp-001 \n", 32, &normalized, &error));
  g_assert_no_error(error);
  g_assert_cmpstr(normalized, ==, "stamp-001");

  g_free(normalized);
}

static void
test_normalize_rejects_invalid_utf8(void)
{
  gchar invalid_bytes[] = { (gchar)0xff, '\0' };
  gchar *normalized = NULL;
  GError *error = NULL;

  g_assert_false(philatelist_input_normalize(invalid_bytes, 32, &normalized, &error));
  g_assert_error(error, PHILATELIST_INPUT_ERROR, PHILATELIST_INPUT_ERROR_INVALID_UTF8);
  g_assert_null(normalized);

  g_clear_error(&error);
}

static void
test_normalize_enforces_length_limit(void)
{
  gchar *normalized = NULL;
  GError *error = NULL;

  g_assert_false(philatelist_input_normalize("collection-slug-too-long", 8, &normalized, &error));
  g_assert_error(error, PHILATELIST_INPUT_ERROR, PHILATELIST_INPUT_ERROR_TOO_LONG);
  g_assert_null(normalized);

  g_clear_error(&error);
}

static void
test_parse_uint64_rejects_non_numeric_input(void)
{
  guint64 value = 0;
  GError *error = NULL;

  g_assert_false(philatelist_input_parse_uint64("12x", &value, &error));
  g_assert_error(error, PHILATELIST_INPUT_ERROR, PHILATELIST_INPUT_ERROR_INVALID_INTEGER);

  g_clear_error(&error);
}

static void
test_parse_uint64_accepts_trimmed_numeric_input(void)
{
  guint64 value = 0;
  GError *error = NULL;

  g_assert_true(philatelist_input_parse_uint64(" 42 ", &value, &error));
  g_assert_no_error(error);
  g_assert_cmpuint(value, ==, 42);
}

int
main(int argc, char **argv)
{
  g_test_init(&argc, &argv, NULL);

  g_test_add_func("/input/normalize/trims-ascii-whitespace", test_normalize_trims_ascii_whitespace);
  g_test_add_func("/input/normalize/rejects-invalid-utf8", test_normalize_rejects_invalid_utf8);
  g_test_add_func("/input/normalize/enforces-length-limit", test_normalize_enforces_length_limit);
  g_test_add_func("/input/parse-uint64/rejects-non-numeric", test_parse_uint64_rejects_non_numeric_input);
  g_test_add_func("/input/parse-uint64/accepts-trimmed-numeric", test_parse_uint64_accepts_trimmed_numeric_input);

  return g_test_run();
}
