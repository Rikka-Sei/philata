#include <glib.h>
#include <glib/gstdio.h>

#include "philata/migrate.h"
#include "philata/settings.h"

static void
init_sqlite_config(PhilataConfig *config,
                   const gchar *db_path,
                   const gchar *migration_dir)
{
  memset(config, 0, sizeof(*config));
  config->db_backend = PHILATA_DB_BACKEND_SQLITE;
  config->sqlite_path = g_strdup(db_path);
  config->migration_dir = g_strdup(migration_dir);
  config->template_system_dirs = g_ptr_array_new_with_free_func(g_free);
}

static void
clear_inline_config(PhilataConfig *config)
{
  g_free(config->sqlite_path);
  g_free(config->migration_dir);
  if (config->template_system_dirs != NULL) {
    g_ptr_array_unref(config->template_system_dirs);
  }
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
run_with_db(void (*body)(PhilataConfig *config), const gchar *tag)
{
  gchar *db_path = g_strdup_printf("%s/philata-settings-%s.db", g_get_tmp_dir(), tag);
  gchar *migration_dir = project_migrations_dir();
  PhilataConfig config;
  GError *error = NULL;

  g_remove(db_path);
  init_sqlite_config(&config, db_path, migration_dir);
  g_assert_true(philata_migrate_apply_pending(&config, NULL, &error));
  g_assert_no_error(error);

  body(&config);

  clear_inline_config(&config);
  g_assert_cmpint(g_remove(db_path), ==, 0);
  g_free(db_path);
  g_free(migration_dir);
}

static void
body_seed_default_title(PhilataConfig *config)
{
  gchar *value = NULL;
  g_assert_true(philata_settings_get(config, "site_title", &value, NULL));
  g_assert_cmpstr(value, ==, "philata");
  g_free(value);
}

static void
body_set_then_get(PhilataConfig *config)
{
  gchar *value = NULL;
  g_assert_true(philata_settings_set(config, "site_title", "我的邮集", NULL));
  g_assert_true(philata_settings_get(config, "site_title", &value, NULL));
  g_assert_cmpstr(value, ==, "我的邮集");
  g_free(value);

  /* 覆盖写：upsert 应替换旧值而非重复插入。 */
  value = NULL;
  g_assert_true(philata_settings_set(config, "site_title", "第二版", NULL));
  g_assert_true(philata_settings_get(config, "site_title", &value, NULL));
  g_assert_cmpstr(value, ==, "第二版");
  g_free(value);
}

static void
body_missing_key_is_null(PhilataConfig *config)
{
  gchar *value = NULL;
  /* 不存在的键不算错误：返回 TRUE 且 *value 为 NULL。 */
  g_assert_true(philata_settings_get(config, "no_such_key", &value, NULL));
  g_assert_null(value);
}

static void
test_seed_default_title(void)
{
  run_with_db(body_seed_default_title, "seed");
}

static void
test_set_then_get(void)
{
  run_with_db(body_set_then_get, "set");
}

static void
test_missing_key_is_null(void)
{
  run_with_db(body_missing_key_is_null, "missing");
}

int
main(int argc, char **argv)
{
  g_test_init(&argc, &argv, NULL);
  g_log_set_always_fatal(G_LOG_LEVEL_ERROR);

  g_test_add_func("/settings/seed-default-title", test_seed_default_title);
  g_test_add_func("/settings/set-then-get", test_set_then_get);
  g_test_add_func("/settings/missing-key-is-null", test_missing_key_is_null);

  return g_test_run();
}
