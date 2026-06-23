#include <glib.h>
#include <glib/gstdio.h>

#include "philata/collection.h"
#include "philata/migrate.h"
#include "philata/share.h"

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
  config->template_compiled_cache_enabled = TRUE;
  config->template_render_cache_enabled = TRUE;
  config->template_render_cache_entries = 16;
  config->template_render_cache_ttl_sec = 60;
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
test_create_and_authenticate_collection_share_link(void)
{
  gchar *db_path = g_build_filename(g_get_tmp_dir(), "philata-share-link.db", NULL);
  gchar *migration_dir = project_migrations_dir();
  PhilataConfig config;
  gint64 collection_id = 0;
  gint64 resolved_collection_id = 0;
  gchar *share_token = NULL;
  gboolean authenticated = FALSE;
  GError *error = NULL;

  g_remove(db_path);
  init_sqlite_config(&config, db_path, migration_dir);
  g_assert_true(philata_migrate_apply_pending(&config, NULL, &error));
  g_assert_no_error(error);
  g_assert_true(philata_collection_create(&config,
                                              "private-album",
                                              "Private Album",
                                              "Only via share",
                                              FALSE,
                                              &collection_id,
                                              &error));
  g_assert_no_error(error);

  g_assert_true(philata_share_create_collection_link(&config,
                                                         collection_id,
                                                         "share-password-123",
                                                         NULL,
                                                         &share_token,
                                                         &error));
  g_assert_no_error(error);
  g_assert_nonnull(share_token);

  g_assert_true(philata_share_lookup_collection_id(&config, share_token, &resolved_collection_id, &error));
  g_assert_no_error(error);
  g_assert_cmpint(resolved_collection_id, ==, collection_id);

  g_assert_true(philata_share_authenticate_collection_link(&config,
                                                               share_token,
                                                               "share-password-123",
                                                               &authenticated,
                                                               &resolved_collection_id,
                                                               &error));
  g_assert_no_error(error);
  g_assert_true(authenticated);
  g_assert_cmpint(resolved_collection_id, ==, collection_id);

  authenticated = TRUE;
  resolved_collection_id = 0;
  g_assert_true(philata_share_authenticate_collection_link(&config,
                                                               share_token,
                                                               "wrong-password",
                                                               &authenticated,
                                                               &resolved_collection_id,
                                                               &error));
  g_assert_no_error(error);
  g_assert_false(authenticated);
  g_assert_cmpint(resolved_collection_id, ==, collection_id);

  clear_inline_config(&config);
  g_assert_cmpint(g_remove(db_path), ==, 0);
  g_free(share_token);
  g_free(db_path);
  g_free(migration_dir);
}

static void
test_expired_collection_share_link_is_rejected(void)
{
  gchar *db_path = g_build_filename(g_get_tmp_dir(), "philata-share-expiry.db", NULL);
  gchar *migration_dir = project_migrations_dir();
  PhilataConfig config;
  gint64 collection_id = 0;
  gint64 resolved_collection_id = 0;
  gchar *share_token = NULL;
  gboolean authenticated = FALSE;
  GError *error = NULL;

  g_remove(db_path);
  init_sqlite_config(&config, db_path, migration_dir);
  g_assert_true(philata_migrate_apply_pending(&config, NULL, &error));
  g_assert_no_error(error);
  g_assert_true(philata_collection_create(&config,
                                              "expired-album",
                                              "Expired Album",
                                              "Only reachable via an expired share",
                                              FALSE,
                                              &collection_id,
                                              &error));
  g_assert_no_error(error);

  g_assert_true(philata_share_create_collection_link(&config,
                                                         collection_id,
                                                         "share-password-123",
                                                         "2000-01-01 00:00:00",
                                                         &share_token,
                                                         &error));
  g_assert_no_error(error);
  g_assert_nonnull(share_token);

  resolved_collection_id = 0;
  g_assert_true(philata_share_lookup_collection_id(&config, share_token, &resolved_collection_id, &error));
  g_assert_no_error(error);
  g_assert_cmpint(resolved_collection_id, ==, 0);

  authenticated = TRUE;
  resolved_collection_id = 0;
  g_assert_true(philata_share_authenticate_collection_link(&config,
                                                               share_token,
                                                               "share-password-123",
                                                               &authenticated,
                                                               &resolved_collection_id,
                                                               &error));
  g_assert_no_error(error);
  g_assert_false(authenticated);

  clear_inline_config(&config);
  g_assert_cmpint(g_remove(db_path), ==, 0);
  g_free(share_token);
  g_free(db_path);
  g_free(migration_dir);
}

static void
test_unexpired_collection_share_link_is_resolvable(void)
{
  gchar *db_path = g_build_filename(g_get_tmp_dir(), "philata-share-future.db", NULL);
  gchar *migration_dir = project_migrations_dir();
  PhilataConfig config;
  gint64 collection_id = 0;
  gint64 resolved_collection_id = 0;
  gchar *share_token = NULL;
  gboolean authenticated = FALSE;
  GError *error = NULL;

  g_remove(db_path);
  init_sqlite_config(&config, db_path, migration_dir);
  g_assert_true(philata_migrate_apply_pending(&config, NULL, &error));
  g_assert_no_error(error);
  g_assert_true(philata_collection_create(&config,
                                              "future-album",
                                              "Future Album",
                                              "Reachable until the far future",
                                              FALSE,
                                              &collection_id,
                                              &error));
  g_assert_no_error(error);

  g_assert_true(philata_share_create_collection_link(&config,
                                                         collection_id,
                                                         "share-password-123",
                                                         "2999-01-01 00:00:00",
                                                         &share_token,
                                                         &error));
  g_assert_no_error(error);

  g_assert_true(philata_share_authenticate_collection_link(&config,
                                                               share_token,
                                                               "share-password-123",
                                                               &authenticated,
                                                               &resolved_collection_id,
                                                               &error));
  g_assert_no_error(error);
  g_assert_true(authenticated);
  g_assert_cmpint(resolved_collection_id, ==, collection_id);

  clear_inline_config(&config);
  g_assert_cmpint(g_remove(db_path), ==, 0);
  g_free(share_token);
  g_free(db_path);
  g_free(migration_dir);
}

static void
test_list_and_revoke_collection_share_link(void)
{
  gchar *db_path = g_build_filename(g_get_tmp_dir(), "philata-share-revoke.db", NULL);
  gchar *migration_dir = project_migrations_dir();
  PhilataConfig config;
  gint64 collection_id = 0;
  gchar *share_token = NULL;
  GPtrArray *links = NULL;
  PhilataShareLink *link = NULL;
  GError *error = NULL;

  g_remove(db_path);
  init_sqlite_config(&config, db_path, migration_dir);
  g_assert_true(philata_migrate_apply_pending(&config, NULL, &error));
  g_assert_no_error(error);
  g_assert_true(philata_collection_create(&config,
                                              "revocable-album",
                                              "Revocable Album",
                                              "Shared then revoked",
                                              FALSE,
                                              &collection_id,
                                              &error));
  g_assert_no_error(error);

  g_assert_true(philata_share_create_collection_link(&config,
                                                         collection_id,
                                                         "share-password-123",
                                                         NULL,
                                                         &share_token,
                                                         &error));
  g_assert_no_error(error);
  g_assert_nonnull(share_token);

  /* 创建后应能在列表中找到该分享链接。 */
  g_assert_true(philata_share_list_for_collection(&config, collection_id, &links, &error));
  g_assert_no_error(error);
  g_assert_nonnull(links);
  g_assert_cmpuint(links->len, ==, 1);
  link = g_ptr_array_index(links, 0);
  g_assert_cmpstr(link->share_token, ==, share_token);
  g_assert_null(link->expires_at);
  g_assert_true(link->has_password);
  g_ptr_array_unref(links);
  links = NULL;

  /* 撤销后应从列表中消失。 */
  g_assert_true(philata_share_revoke(&config, share_token, &error));
  g_assert_no_error(error);

  g_assert_true(philata_share_list_for_collection(&config, collection_id, &links, &error));
  g_assert_no_error(error);
  g_assert_nonnull(links);
  g_assert_cmpuint(links->len, ==, 0);
  g_ptr_array_unref(links);

  /* 撤销后令牌不再可解析到集合。 */
  gint64 resolved_collection_id = -1;
  g_assert_true(philata_share_lookup_collection_id(&config, share_token, &resolved_collection_id, &error));
  g_assert_no_error(error);
  g_assert_cmpint(resolved_collection_id, ==, 0);

  clear_inline_config(&config);
  g_assert_cmpint(g_remove(db_path), ==, 0);
  g_free(share_token);
  g_free(db_path);
  g_free(migration_dir);
}

int
main(int argc, char **argv)
{
  g_test_init(&argc, &argv, NULL);
  g_log_set_always_fatal(G_LOG_LEVEL_ERROR);

  g_test_add_func("/share/create-and-authenticate-collection-link",
                  test_create_and_authenticate_collection_share_link);
  g_test_add_func("/share/expired-collection-link-rejected",
                  test_expired_collection_share_link_is_rejected);
  g_test_add_func("/share/unexpired-collection-link-resolvable",
                  test_unexpired_collection_share_link_is_resolvable);
  g_test_add_func("/share/list-and-revoke-collection-link",
                  test_list_and_revoke_collection_share_link);

  return g_test_run();
}
