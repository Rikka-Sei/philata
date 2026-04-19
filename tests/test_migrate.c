#include <glib.h>
#include <glib/gstdio.h>
#include <sqlite3.h>

#include "philatelist/migrate.h"
#include "philatelist/orm.h"

#include "test_mariadb_env.h"

static gchar *
make_backend_dir(const gchar *root_dir,
                 const gchar *backend)
{
  gchar *path = g_build_filename(root_dir, backend, NULL);

  g_assert_cmpint(g_mkdir_with_parents(path, 0700), ==, 0);
  return path;
}

static void
write_file(const gchar *path,
           const gchar *contents)
{
  g_assert_true(g_file_set_contents(path, contents, -1, NULL));
}

static void
test_discovers_sqlite_migrations_in_numeric_order(void)
{
  gchar *root_dir = g_dir_make_tmp("philatelist-migrate-XXXXXX", NULL);
  gchar *sqlite_dir = NULL;
  gchar *first = NULL;
  gchar *second = NULL;
  PhilatelistMigrationPlan *plan = NULL;
  GError *error = NULL;

  g_assert_nonnull(root_dir);
  sqlite_dir = make_backend_dir(root_dir, "sqlite");
  first = g_build_filename(sqlite_dir, "002_indexes.sql", NULL);
  second = g_build_filename(sqlite_dir, "001_initial.sql", NULL);

  write_file(first, "-- second\n");
  write_file(second, "-- first\n");

  plan = philatelist_migrate_discover(root_dir, PHILATELIST_DB_BACKEND_SQLITE, &error);
  g_assert_no_error(error);
  g_assert_nonnull(plan);
  g_assert_cmpuint(philatelist_migration_plan_length(plan), ==, 2);
  g_assert_cmpuint(philatelist_migration_plan_get(plan, 0)->version, ==, 1);
  g_assert_cmpstr(philatelist_migration_plan_get(plan, 0)->name, ==, "initial");
  g_assert_cmpuint(philatelist_migration_plan_get(plan, 1)->version, ==, 2);
  g_assert_cmpstr(philatelist_migration_plan_get(plan, 1)->name, ==, "indexes");

  philatelist_migration_plan_free(plan);
  g_assert_cmpint(g_remove(first), ==, 0);
  g_assert_cmpint(g_remove(second), ==, 0);
  g_assert_cmpint(g_rmdir(sqlite_dir), ==, 0);
  g_assert_cmpint(g_rmdir(root_dir), ==, 0);
  g_free(first);
  g_free(second);
  g_free(sqlite_dir);
  g_free(root_dir);
}

static void
test_selects_backend_specific_directory(void)
{
  gchar *root_dir = g_dir_make_tmp("philatelist-migrate-XXXXXX", NULL);
  gchar *sqlite_dir = NULL;
  gchar *mariadb_dir = NULL;
  gchar *sqlite_file = NULL;
  gchar *mariadb_file = NULL;
  PhilatelistMigrationPlan *plan = NULL;
  GError *error = NULL;

  g_assert_nonnull(root_dir);
  sqlite_dir = make_backend_dir(root_dir, "sqlite");
  mariadb_dir = make_backend_dir(root_dir, "mariadb");
  sqlite_file = g_build_filename(sqlite_dir, "001_sqlite_only.sql", NULL);
  mariadb_file = g_build_filename(mariadb_dir, "001_mariadb_only.sql", NULL);

  write_file(sqlite_file, "-- sqlite\n");
  write_file(mariadb_file, "-- mariadb\n");

  plan = philatelist_migrate_discover(root_dir, PHILATELIST_DB_BACKEND_MARIADB, &error);
  g_assert_no_error(error);
  g_assert_nonnull(plan);
  g_assert_cmpuint(philatelist_migration_plan_length(plan), ==, 1);
  g_assert_cmpstr(philatelist_migration_plan_get(plan, 0)->name, ==, "mariadb_only");

  philatelist_migration_plan_free(plan);
  g_assert_cmpint(g_remove(sqlite_file), ==, 0);
  g_assert_cmpint(g_remove(mariadb_file), ==, 0);
  g_assert_cmpint(g_rmdir(sqlite_dir), ==, 0);
  g_assert_cmpint(g_rmdir(mariadb_dir), ==, 0);
  g_assert_cmpint(g_rmdir(root_dir), ==, 0);
  g_free(sqlite_file);
  g_free(mariadb_file);
  g_free(sqlite_dir);
  g_free(mariadb_dir);
  g_free(root_dir);
}

static gint
count_rows(sqlite3 *db,
           const gchar *sql)
{
  sqlite3_stmt *stmt = NULL;
  gint count = -1;

  g_assert_cmpint(sqlite3_prepare_v2(db, sql, -1, &stmt, NULL), ==, SQLITE_OK);
  g_assert_cmpint(sqlite3_step(stmt), ==, SQLITE_ROW);
  count = sqlite3_column_int(stmt, 0);
  g_assert_cmpint(sqlite3_finalize(stmt), ==, SQLITE_OK);

  return count;
}

static void
test_apply_pending_migrations_auto_detects_and_skips_applied_versions(void)
{
  gchar *root_dir = g_dir_make_tmp("philatelist-migrate-XXXXXX", NULL);
  gchar *sqlite_dir = NULL;
  gchar *first = NULL;
  gchar *second = NULL;
  gchar *db_path = NULL;
  PhilatelistConfig config = { 0 };
  GError *error = NULL;
  guint applied_count = 0;
  sqlite3 *db = NULL;

  g_assert_nonnull(root_dir);
  sqlite_dir = make_backend_dir(root_dir, "sqlite");
  first = g_build_filename(sqlite_dir, "001_initial.sql", NULL);
  second = g_build_filename(sqlite_dir, "002_add_tags.sql", NULL);
  db_path = g_build_filename(root_dir, "test.db", NULL);

  write_file(first,
             "CREATE TABLE schema_migrations ("
             "version INTEGER PRIMARY KEY,"
             "name TEXT NOT NULL,"
             "applied_at TEXT NOT NULL DEFAULT CURRENT_TIMESTAMP"
             ");"
             "CREATE TABLE collections (id INTEGER PRIMARY KEY, title TEXT NOT NULL);");
  write_file(second,
             "CREATE TABLE tags (id INTEGER PRIMARY KEY, name TEXT NOT NULL);");

  config.db_backend = PHILATELIST_DB_BACKEND_SQLITE;
  config.sqlite_path = g_strdup(db_path);
  config.migration_dir = g_strdup(root_dir);

  gboolean ok = philatelist_migrate_apply_pending(&config, &applied_count, &error);
  if (!ok && error != NULL) {
    g_printerr("migrate error: %s\n", error->message);
  } else if (!ok) {
    g_printerr("migrate error: no error object provided\n");
  }
  g_assert_true(ok);
  g_assert_no_error(error);
  g_assert_cmpuint(applied_count, ==, 2);

  applied_count = 999;
  g_assert_true(philatelist_migrate_apply_pending(&config, &applied_count, &error));
  g_assert_no_error(error);
  g_assert_cmpuint(applied_count, ==, 0);

  g_assert_cmpint(sqlite3_open_v2(db_path, &db, SQLITE_OPEN_READONLY, NULL), ==, SQLITE_OK);
  g_assert_cmpint(count_rows(db, "SELECT COUNT(*) FROM schema_migrations"), ==, 2);
  g_assert_cmpint(count_rows(db, "SELECT COUNT(*) FROM sqlite_master WHERE type='table' AND name='collections'"), ==, 1);
  g_assert_cmpint(count_rows(db, "SELECT COUNT(*) FROM sqlite_master WHERE type='table' AND name='tags'"), ==, 1);
  g_assert_cmpint(sqlite3_close(db), ==, SQLITE_OK);

  g_free(config.sqlite_path);
  g_free(config.migration_dir);
  g_assert_cmpint(g_remove(first), ==, 0);
  g_assert_cmpint(g_remove(second), ==, 0);
  g_assert_cmpint(g_remove(db_path), ==, 0);
  g_assert_cmpint(g_rmdir(sqlite_dir), ==, 0);
  g_assert_cmpint(g_rmdir(root_dir), ==, 0);
  g_free(first);
  g_free(second);
  g_free(db_path);
  g_free(sqlite_dir);
  g_free(root_dir);
}

static void
test_apply_pending_mariadb_migrations_with_live_server(void)
{
  PhilatelistConfig config;
  PhilatelistOrm *orm = NULL;
  GdaDataModel *model = NULL;
  const GValue *value = NULL;
  GError *error = NULL;
  guint applied_count = 0;

  if (!mariadb_test_env_available()) {
    g_test_skip("MariaDB integration environment is not configured");
    return;
  }

  init_live_mariadb_config_from_env(&config);
  g_assert_true(philatelist_migrate_apply_pending(&config, &applied_count, &error));
  g_assert_no_error(error);
  g_assert_cmpuint(applied_count, ==, 4);

  orm = philatelist_orm_open(&config, &error);
  g_assert_no_error(error);
  g_assert_nonnull(orm);

  model = philatelist_orm_execute_select(orm,
                                         "SELECT COUNT(*) FROM schema_migrations",
                                         &error);
  g_assert_no_error(error);
  g_assert_nonnull(model);
  value = gda_data_model_get_value_at(model, 0, 0, &error);
  g_assert_no_error(error);
  g_assert_cmpint((gint) philatelist_orm_value_as_int64(value), ==, 4);
  g_object_unref(model);

  philatelist_orm_close(orm);
  clear_inline_config(&config);
}

int
main(int argc, char **argv)
{
  g_test_init(&argc, &argv, NULL);
  g_log_set_always_fatal(G_LOG_LEVEL_ERROR);

  g_test_add_func("/migrate/discover/sqlite-orders-by-version", test_discovers_sqlite_migrations_in_numeric_order);
  g_test_add_func("/migrate/discover/selects-backend-specific-directory", test_selects_backend_specific_directory);
  g_test_add_func("/migrate/apply/auto-detects-and-skips-applied-versions",
                  test_apply_pending_migrations_auto_detects_and_skips_applied_versions);
  g_test_add_func("/migrate/apply/live-mariadb", test_apply_pending_mariadb_migrations_with_live_server);

  return g_test_run();
}
