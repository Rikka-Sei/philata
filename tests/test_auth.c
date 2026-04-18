#include <glib.h>
#include <glib/gstdio.h>

#include "philatelist/auth.h"
#include "philatelist/migrate.h"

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
test_hash_and_verify_password_roundtrip(void)
{
  gchar *password_hash = NULL;
  GError *error = NULL;

  g_assert_true(philatelist_auth_hash_password("correct horse battery staple",
                                               &password_hash,
                                               &error));
  g_assert_no_error(error);
  g_assert_nonnull(password_hash);
  g_assert_true(philatelist_auth_verify_password("correct horse battery staple", password_hash));
  g_assert_false(philatelist_auth_verify_password("wrong password", password_hash));

  g_free(password_hash);
}

static void
test_create_list_authenticate_and_update_admin_password(void)
{
  gchar *db_path = g_build_filename(g_get_tmp_dir(), "philatelist-auth-test.db", NULL);
  gchar *migration_dir = project_migrations_dir();
  PhilatelistConfig config;
  GPtrArray *usernames = NULL;
  gboolean authenticated = FALSE;
  gboolean updated = FALSE;
  GError *error = NULL;

  g_remove(db_path);
  init_sqlite_config(&config, db_path, migration_dir);

  g_assert_true(philatelist_migrate_apply_pending(&config, NULL, &error));
  g_assert_no_error(error);
  g_assert_true(philatelist_auth_create_admin(&config, " admin ", "password123", &error));
  g_assert_no_error(error);

  usernames = philatelist_auth_list_admin_usernames(&config, &error);
  g_assert_no_error(error);
  g_assert_nonnull(usernames);
  g_assert_cmpuint(usernames->len, ==, 1);
  g_assert_cmpstr(g_ptr_array_index(usernames, 0), ==, "admin");
  g_ptr_array_unref(usernames);

  g_assert_true(philatelist_auth_authenticate_admin(&config, "admin", "password123", &authenticated, &error));
  g_assert_no_error(error);
  g_assert_true(authenticated);

  g_assert_true(philatelist_auth_set_admin_password(&config, "admin", "new-password-456", &updated, &error));
  g_assert_no_error(error);
  g_assert_true(updated);

  authenticated = FALSE;
  g_assert_true(philatelist_auth_authenticate_admin(&config, "admin", "password123", &authenticated, &error));
  g_assert_no_error(error);
  g_assert_false(authenticated);

  authenticated = FALSE;
  g_assert_true(philatelist_auth_authenticate_admin(&config, "admin", "new-password-456", &authenticated, &error));
  g_assert_no_error(error);
  g_assert_true(authenticated);

  clear_inline_config(&config);
  g_assert_cmpint(g_remove(db_path), ==, 0);
  g_free(db_path);
  g_free(migration_dir);
}

static void
test_duplicate_admin_is_rejected_and_delete_removes_admin(void)
{
  gchar *db_path = g_build_filename(g_get_tmp_dir(), "philatelist-auth-duplicate.db", NULL);
  gchar *migration_dir = project_migrations_dir();
  PhilatelistConfig config;
  gboolean deleted = FALSE;
  gboolean authenticated = FALSE;
  GError *error = NULL;

  g_remove(db_path);
  init_sqlite_config(&config, db_path, migration_dir);

  g_assert_true(philatelist_migrate_apply_pending(&config, NULL, &error));
  g_assert_no_error(error);
  g_assert_true(philatelist_auth_create_admin(&config, "admin", "password123", &error));
  g_assert_no_error(error);

  g_assert_false(philatelist_auth_create_admin(&config, "admin", "password123", &error));
  g_assert_error(error, PHILATELIST_AUTH_ERROR, PHILATELIST_AUTH_ERROR_ALREADY_EXISTS);
  g_clear_error(&error);

  g_assert_true(philatelist_auth_delete_admin(&config, "admin", &deleted, &error));
  g_assert_no_error(error);
  g_assert_true(deleted);

  g_assert_true(philatelist_auth_authenticate_admin(&config, "admin", "password123", &authenticated, &error));
  g_assert_no_error(error);
  g_assert_false(authenticated);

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

  g_test_add_func("/auth/password/hash-and-verify-roundtrip",
                  test_hash_and_verify_password_roundtrip);
  g_test_add_func("/auth/admin/create-list-authenticate-and-update-password",
                  test_create_list_authenticate_and_update_admin_password);
  g_test_add_func("/auth/admin/duplicate-is-rejected-and-delete-removes-admin",
                  test_duplicate_admin_is_rejected_and_delete_removes_admin);

  return g_test_run();
}
