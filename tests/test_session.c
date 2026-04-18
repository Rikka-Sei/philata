#include <glib.h>
#include <glib/gstdio.h>

#include "philatelist/auth.h"
#include "philatelist/migrate.h"
#include "philatelist/session.h"

static void
init_sqlite_config(PhilatelistConfig *config,
                   const gchar *db_path,
                   const gchar *migration_dir)
{
  memset(config, 0, sizeof(*config));
  config->db_backend = PHILATELIST_DB_BACKEND_SQLITE;
  config->sqlite_path = g_strdup(db_path);
  config->migration_dir = g_strdup(migration_dir);
  config->template_system_dirs = g_ptr_array_new_with_free_func(g_free);
  config->template_compiled_cache_enabled = TRUE;
  config->template_render_cache_enabled = TRUE;
  config->template_render_cache_entries = 16;
  config->template_render_cache_ttl_sec = 60;
}

static void
clear_inline_config(PhilatelistConfig *config)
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
test_create_and_validate_admin_session(void)
{
  gchar *db_path = g_build_filename(g_get_tmp_dir(), "philatelist-session-test.db", NULL);
  gchar *migration_dir = project_migrations_dir();
  PhilatelistConfig config;
  gchar *session_token = NULL;
  gchar *username = NULL;
  GError *error = NULL;

  g_remove(db_path);
  init_sqlite_config(&config, db_path, migration_dir);

  g_assert_true(philatelist_migrate_apply_pending(&config, NULL, &error));
  g_assert_no_error(error);
  g_assert_true(philatelist_auth_create_admin(&config, "admin", "password123", &error));
  g_assert_no_error(error);

  g_assert_true(philatelist_session_create_for_admin(&config, "admin", &session_token, &error));
  g_assert_no_error(error);
  g_assert_nonnull(session_token);

  g_assert_true(philatelist_session_validate(&config, session_token, &username, &error));
  g_assert_no_error(error);
  g_assert_cmpstr(username, ==, "admin");

  g_free(username);
  g_free(session_token);
  clear_inline_config(&config);
  g_assert_cmpint(g_remove(db_path), ==, 0);
  g_free(db_path);
  g_free(migration_dir);
}

static void
test_invalid_session_token_is_rejected(void)
{
  gchar *db_path = g_build_filename(g_get_tmp_dir(), "philatelist-session-invalid.db", NULL);
  gchar *migration_dir = project_migrations_dir();
  PhilatelistConfig config;
  gchar *username = NULL;
  GError *error = NULL;

  g_remove(db_path);
  init_sqlite_config(&config, db_path, migration_dir);

  g_assert_true(philatelist_migrate_apply_pending(&config, NULL, &error));
  g_assert_no_error(error);
  g_assert_true(philatelist_session_validate(&config, "deadbeef", &username, &error));
  g_assert_no_error(error);
  g_assert_null(username);

  clear_inline_config(&config);
  g_assert_cmpint(g_remove(db_path), ==, 0);
  g_free(db_path);
  g_free(migration_dir);
}

int
main(int argc, char **argv)
{
  g_test_init(&argc, &argv, NULL);
  g_log_set_always_fatal(G_LOG_LEVEL_ERROR);

  g_test_add_func("/session/create-and-validate-admin-session",
                  test_create_and_validate_admin_session);
  g_test_add_func("/session/invalid-token-is-rejected",
                  test_invalid_session_token_is_rejected);

  return g_test_run();
}
