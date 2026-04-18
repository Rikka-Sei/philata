#include <glib.h>
#include <glib/gstdio.h>

#include "philatelist/db.h"

static PhilatelistConfig
make_sqlite_config(const gchar *sqlite_path)
{
  PhilatelistConfig config = { 0 };

  config.db_backend = PHILATELIST_DB_BACKEND_SQLITE;
  config.sqlite_path = g_strdup(sqlite_path);
  return config;
}

static PhilatelistConfig
make_mariadb_config(void)
{
  PhilatelistConfig config = { 0 };

  config.db_backend = PHILATELIST_DB_BACKEND_MARIADB;
  config.mariadb_host = g_strdup("127.0.0.1");
  config.mariadb_port = 3306;
  config.mariadb_database = g_strdup("philatelist");
  config.mariadb_user = g_strdup("collector");
  config.mariadb_password = g_strdup("secret");
  return config;
}

static void
free_inline_config(PhilatelistConfig *config)
{
  g_free(config->sqlite_path);
  g_free(config->mariadb_host);
  g_free(config->mariadb_database);
  g_free(config->mariadb_user);
  g_free(config->mariadb_password);
}

static void
test_validate_rejects_missing_sqlite_path(void)
{
  PhilatelistConfig config = { 0 };
  GError *error = NULL;

  config.db_backend = PHILATELIST_DB_BACKEND_SQLITE;

  g_assert_false(philatelist_db_validate_config(&config, &error));
  g_assert_error(error, PHILATELIST_DB_ERROR, PHILATELIST_DB_ERROR_INVALID_CONFIG);

  g_clear_error(&error);
}

static void
test_describe_target_formats_mariadb_target(void)
{
  PhilatelistConfig config = make_mariadb_config();
  gchar *description = philatelist_db_describe_target(&config);

  g_assert_cmpstr(description, ==, "mariadb://collector@127.0.0.1:3306/philatelist");

  g_free(description);
  free_inline_config(&config);
}

static void
test_open_sqlite_database(void)
{
  gchar *db_path = g_build_filename(g_get_tmp_dir(), "philatelist-test.db", NULL);
  PhilatelistConfig config = make_sqlite_config(db_path);
  PhilatelistDb *db = NULL;
  GError *error = NULL;

  g_remove(db_path);

  db = philatelist_db_open(&config, &error);
  g_assert_no_error(error);
  g_assert_nonnull(db);
  g_assert_cmpint(philatelist_db_backend(db), ==, PHILATELIST_DB_BACKEND_SQLITE);

  philatelist_db_close(db);
  g_assert_cmpint(g_remove(db_path), ==, 0);
  free_inline_config(&config);
  g_free(db_path);
}

int
main(int argc, char **argv)
{
  g_test_init(&argc, &argv, NULL);

  g_test_add_func("/db/validate/rejects-missing-sqlite-path", test_validate_rejects_missing_sqlite_path);
  g_test_add_func("/db/describe-target/formats-mariadb-target", test_describe_target_formats_mariadb_target);
  g_test_add_func("/db/open/sqlite-database", test_open_sqlite_database);

  return g_test_run();
}
