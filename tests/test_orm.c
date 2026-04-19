#include <glib.h>
#include <glib/gstdio.h>

#include "philatelist/migrate.h"
#include "philatelist/orm.h"

#include "test_mariadb_env.h"

static void
init_sqlite_config(PhilatelistConfig *config,
                   const gchar *db_path,
                   const gchar *migration_dir)
{
  memset(config, 0, sizeof(*config));
  config->db_backend = PHILATELIST_DB_BACKEND_SQLITE;
  config->sqlite_path = g_strdup(db_path);
  config->migration_dir = g_strdup(migration_dir);
  config->storage_root_dir = g_strdup_printf("%s.storage", db_path);
  config->template_system_dirs = g_ptr_array_new_with_free_func(g_free);
}

static void
init_mariadb_config(PhilatelistConfig *config)
{
  memset(config, 0, sizeof(*config));
  config->db_backend = PHILATELIST_DB_BACKEND_MARIADB;
  config->mariadb_host = g_strdup("127.0.0.1");
  config->mariadb_port = 3306;
  config->mariadb_database = g_strdup("philatelist");
  config->mariadb_user = g_strdup("collector");
  config->mariadb_password = g_strdup("secret");
  config->migration_dir = g_strdup("./migrations");
  config->storage_root_dir = g_strdup("./storage");
  config->template_system_dirs = g_ptr_array_new_with_free_func(g_free);
}

static gchar *
project_migrations_dir(void)
{
  gchar *cwd = g_get_current_dir();
  gchar *dir = g_canonicalize_filename("../migrations", cwd);
  g_free(cwd);
  return dir;
}

static void
test_orm_rejects_missing_sqlite_path(void)
{
  PhilatelistConfig config = { 0 };
  GError *error = NULL;

  config.db_backend = PHILATELIST_DB_BACKEND_SQLITE;

  g_assert_false(philatelist_orm_validate_config(&config, &error));
  g_assert_error(error, PHILATELIST_ORM_ERROR, PHILATELIST_ORM_ERROR_INVALID_CONFIG);
  g_clear_error(&error);
}

static void
test_orm_describes_mariadb_target(void)
{
  PhilatelistConfig config;
  gchar *description = NULL;

  init_mariadb_config(&config);
  description = philatelist_orm_describe_target(&config);

  g_assert_cmpstr(description, ==, "mysql://collector@127.0.0.1:3306/philatelist");

  g_free(description);
  clear_inline_config(&config);
}

static void
test_orm_opens_sqlite_provider(void)
{
  gchar *db_path = g_build_filename(g_get_tmp_dir(), "philatelist-orm.db", NULL);
  gchar *migration_dir = project_migrations_dir();
  PhilatelistConfig config;
  PhilatelistOrm *orm = NULL;
  GError *error = NULL;

  g_remove(db_path);
  init_sqlite_config(&config, db_path, migration_dir);

  orm = philatelist_orm_open(&config, &error);
  g_assert_no_error(error);
  g_assert_nonnull(orm);
  g_assert_cmpstr(philatelist_orm_provider_name(orm), ==, "SQLite");

  philatelist_orm_close(orm);
  clear_inline_config(&config);
  g_assert_cmpint(g_remove(db_path), ==, 0);
  g_free(db_path);
  g_free(migration_dir);
}

static void
test_orm_executes_sqlite_statement_with_results(void)
{
  gchar *db_path = g_build_filename(g_get_tmp_dir(), "philatelist-orm-results.db", NULL);
  gchar *migration_dir = project_migrations_dir();
  PhilatelistConfig config;
  PhilatelistOrm *orm = NULL;
  GdaDataModel *model = NULL;
  const GValue *value = NULL;
  GError *error = NULL;

  g_remove(db_path);
  init_sqlite_config(&config, db_path, migration_dir);
  g_assert_true(philatelist_migrate_apply_pending(&config, NULL, &error));
  g_assert_no_error(error);

  orm = philatelist_orm_open(&config, &error);
  g_assert_no_error(error);
  g_assert_nonnull(orm);

  g_assert_cmpint(philatelist_orm_execute_non_select(orm,
                                                     "INSERT INTO collections(slug, title, description, is_public) "
                                                     "VALUES ('china-1897', 'China 1897', 'Public collection', 1)",
                                                     &error),
                  ==,
                  1);
  g_assert_no_error(error);

  model = philatelist_orm_execute_select(orm,
                                         "SELECT title FROM collections WHERE slug='china-1897'",
                                         &error);
  g_assert_no_error(error);
  g_assert_nonnull(model);
  g_assert_cmpint(gda_data_model_get_n_rows(model), ==, 1);
  value = gda_data_model_get_value_at(model, 0, 0, &error);
  g_assert_no_error(error);
  g_assert_cmpstr(g_value_get_string(value), ==, "China 1897");

  g_object_unref(model);
  philatelist_orm_close(orm);
  clear_inline_config(&config);
  g_assert_cmpint(g_remove(db_path), ==, 0);
  g_free(db_path);
  g_free(migration_dir);
}

static void
test_orm_describes_mysql_provider_name(void)
{
  PhilatelistConfig config;

  init_mariadb_config(&config);
  g_assert_cmpstr(philatelist_orm_provider_name_for_backend(config.db_backend), ==, "MySQL");
  clear_inline_config(&config);
}

static void
test_orm_interprets_non_select_result_codes(void)
{
  /* -2 是 libgda 的“成功但无受影响行数”语义，ORM 层需要把它当成功。 */
  g_assert_true(philatelist_orm_non_select_succeeded(3));
  g_assert_true(philatelist_orm_non_select_succeeded(0));
  g_assert_true(philatelist_orm_non_select_succeeded(-2));
  g_assert_false(philatelist_orm_non_select_succeeded(-1));
}

static void
test_orm_opens_live_mariadb_provider(void)
{
  PhilatelistConfig config;
  PhilatelistOrm *orm = NULL;
  GError *error = NULL;

  if (!mariadb_test_env_available()) {
    g_test_skip("MariaDB integration environment is not configured");
    return;
  }

  init_live_mariadb_config_from_env(&config);
  gboolean ok = philatelist_migrate_apply_pending(&config, NULL, &error);
  if (!ok && error != NULL) {
    g_printerr("live mariadb migrate error: %s\n", error->message);
  } else if (!ok) {
    g_printerr("live mariadb migrate error: no error object provided\n");
  }
  g_assert_true(ok);
  g_assert_no_error(error);

  orm = philatelist_orm_open(&config, &error);
  g_assert_no_error(error);
  g_assert_nonnull(orm);
  g_assert_cmpstr(philatelist_orm_provider_name(orm), ==, "MySQL");

  g_assert_cmpint(philatelist_orm_execute_non_select(orm,
                                                     "INSERT INTO collections(slug, title, description, is_public) "
                                                     "VALUES ('mariadb-live', 'MariaDB Live', 'integration', 1)",
                                                     &error),
                  ==,
                  1);
  g_assert_no_error(error);

  g_object_unref(philatelist_orm_execute_select(orm,
                                                "SELECT id FROM collections WHERE slug='mariadb-live'",
                                                &error));
  g_assert_no_error(error);

  philatelist_orm_close(orm);
  clear_inline_config(&config);
}

int
main(int argc, char **argv)
{
  g_test_init(&argc, &argv, NULL);
  g_log_set_always_fatal(G_LOG_LEVEL_ERROR);

  g_test_add_func("/orm/validate/rejects-missing-sqlite-path", test_orm_rejects_missing_sqlite_path);
  g_test_add_func("/orm/describe-target/mariadb", test_orm_describes_mariadb_target);
  g_test_add_func("/orm/open/sqlite-provider", test_orm_opens_sqlite_provider);
  g_test_add_func("/orm/open/live-mariadb-provider", test_orm_opens_live_mariadb_provider);
  g_test_add_func("/orm/execute/sqlite-statement-with-results", test_orm_executes_sqlite_statement_with_results);
  g_test_add_func("/orm/provider/mysql-provider-name", test_orm_describes_mysql_provider_name);
  g_test_add_func("/orm/execute/non-select-result-codes", test_orm_interprets_non_select_result_codes);

  return g_test_run();
}
