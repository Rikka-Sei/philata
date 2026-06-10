#include <glib.h>
#include <glib/gstdio.h>
#include <string.h>

#include "log.h"

static void
test_level_from_string_maps_known_levels(void)
{
  g_assert_cmpint(philatelist_log_level_from_string("error"), ==, PHILATELIST_LOG_ERROR);
  g_assert_cmpint(philatelist_log_level_from_string("warn"), ==, PHILATELIST_LOG_WARN);
  g_assert_cmpint(philatelist_log_level_from_string("info"), ==, PHILATELIST_LOG_INFO);
  g_assert_cmpint(philatelist_log_level_from_string("debug"), ==, PHILATELIST_LOG_DEBUG);
}

static void
test_level_from_string_defaults_to_info(void)
{
  g_assert_cmpint(philatelist_log_level_from_string(NULL), ==, PHILATELIST_LOG_INFO);
  g_assert_cmpint(philatelist_log_level_from_string("bogus"), ==, PHILATELIST_LOG_INFO);
}

static void
test_file_sink_writes_and_filters_by_level(void)
{
  gchar *log_path = g_build_filename(g_get_tmp_dir(), "philatelist-log-sink.log", NULL);
  gchar *contents = NULL;
  GError *error = NULL;

  g_remove(log_path);

  philatelist_log_configure(PHILATELIST_LOG_WARN, FALSE, TRUE, FALSE, log_path, NULL);
  philatelist_log_warn("visible-%d", 42);
  philatelist_log_debug("hidden-debug");
  philatelist_log_shutdown();

  g_assert_true(g_file_get_contents(log_path, &contents, NULL, &error));
  g_assert_no_error(error);
  g_assert_nonnull(g_strstr_len(contents, -1, "WARN"));
  g_assert_nonnull(g_strstr_len(contents, -1, "visible-42"));
  g_assert_null(g_strstr_len(contents, -1, "hidden-debug"));

  /* Restore process-wide defaults so other test binaries are unaffected. */
  philatelist_log_set_level(PHILATELIST_LOG_INFO);

  g_free(contents);
  g_assert_cmpint(g_remove(log_path), ==, 0);
  g_free(log_path);
}

int
main(int argc, char **argv)
{
  g_test_init(&argc, &argv, NULL);

  g_test_add_func("/log/level-from-string/known", test_level_from_string_maps_known_levels);
  g_test_add_func("/log/level-from-string/defaults", test_level_from_string_defaults_to_info);
  g_test_add_func("/log/file-sink/writes-and-filters", test_file_sink_writes_and_filters_by_level);

  return g_test_run();
}
