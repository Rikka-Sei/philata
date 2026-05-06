#include <glib.h>

static const gchar *business_files[] = {
  "auth.c", "collection.c", "search.c", "session.c",
  "share.c", "stamp.c", "tag.c"
};

static const gchar *sql_markers[] = {
  "SELECT ", "INSERT ", "UPDATE ", "DELETE ",
  "CREATE ", "ALTER ", "DROP ", "JOIN ", " FROM ", " WHERE "
};

static void
test_business_modules_do_not_contain_sql(void)
{
  gchar *cwd = g_get_current_dir();
  gchar *source_dir = g_build_filename(cwd, "src", "domain", NULL);
  gboolean any_has_sql = FALSE;

  for (gsize fi = 0; fi < G_N_ELEMENTS(business_files); fi++) {
    gchar *path = g_build_filename(source_dir, business_files[fi], NULL);
    gchar *contents = NULL;
    GError *error = NULL;

    if (!g_file_get_contents(path, &contents, NULL, &error)) {
      g_clear_error(&error);
      g_free(path);
      continue;
    }

    for (gsize mi = 0; mi < G_N_ELEMENTS(sql_markers); mi++) {
      if (strstr(contents, sql_markers[mi]) != NULL) {
        g_test_message("%s contains SQL marker: %s", business_files[fi], sql_markers[mi]);
        any_has_sql = TRUE;
      }
    }

    g_free(contents);
    g_free(path);
  }

  g_free(source_dir);
  g_free(cwd);
  g_assert_false(any_has_sql);
}

int
main(int argc, char **argv)
{
  g_test_init(&argc, &argv, NULL);
  g_test_add_func("/sql-boundary/business-modules-do-not-contain-sql",
                  test_business_modules_do_not_contain_sql);
  return g_test_run();
}
