#include <glib.h>
#include <glib/gstdio.h>

#include "philatelist/backup.h"
#include "philatelist/migrate.h"

static void
test_backup_create_copies_database_and_media(void)
{
  gchar *work_dir = g_dir_make_tmp("philatelist-backup-XXXXXX", NULL);
  gchar *db_path = NULL;
  gchar *storage_root = NULL;
  gchar *media_subdir = NULL;
  gchar *media_file = NULL;
  gchar *dest_dir = NULL;
  gchar *db_backup = NULL;
  gchar *media_backup = NULL;
  PhilatelistConfig config;
  GError *error = NULL;

  g_assert_nonnull(work_dir);
  db_path = g_build_filename(work_dir, "philatelist.db", NULL);
  storage_root = g_build_filename(work_dir, "storage", NULL);
  dest_dir = g_build_filename(work_dir, "backup", NULL);

  memset(&config, 0, sizeof(config));
  config.db_backend = PHILATELIST_DB_BACKEND_SQLITE;
  config.sqlite_path = g_strdup(db_path);
  config.storage_root_dir = g_strdup(storage_root);
  config.migration_dir = g_canonicalize_filename("../migrations", g_get_current_dir());
  config.template_system_dirs = g_ptr_array_new_with_free_func(g_free);

  g_assert_true(philatelist_migrate_apply_pending(&config, NULL, &error));
  g_assert_no_error(error);

  /* A deterministic media file so we can assert it is archived. */
  media_subdir = g_build_filename(storage_root, "images", NULL);
  g_assert_cmpint(g_mkdir_with_parents(media_subdir, 0755), ==, 0);
  media_file = g_build_filename(media_subdir, "sample.png", NULL);
  g_assert_true(g_file_set_contents(media_file, "\x89PNG-data", -1, NULL));

  g_assert_true(philatelist_backup_create(&config, dest_dir, &error));
  g_assert_no_error(error);

  db_backup = g_build_filename(dest_dir, "database.db", NULL);
  media_backup = g_build_filename(dest_dir, "storage", "images", "sample.png", NULL);
  g_assert_true(g_file_test(db_backup, G_FILE_TEST_EXISTS));
  g_assert_true(g_file_test(media_backup, G_FILE_TEST_EXISTS));

  /* Best-effort cleanup of the temporary trees. */
  g_remove(media_backup);
  g_remove(db_backup);
  g_remove(media_file);
  {
    gchar *p = g_build_filename(dest_dir, "storage", "images", NULL);
    g_rmdir(p); g_free(p);
    p = g_build_filename(dest_dir, "storage", NULL);
    g_rmdir(p); g_free(p);
  }
  g_rmdir(dest_dir);
  g_rmdir(media_subdir);
  g_rmdir(storage_root);
  g_remove(db_path);
  g_rmdir(work_dir);

  g_free(config.sqlite_path);
  g_free(config.storage_root_dir);
  g_free(config.migration_dir);
  g_ptr_array_unref(config.template_system_dirs);
  g_free(db_path);
  g_free(storage_root);
  g_free(media_subdir);
  g_free(media_file);
  g_free(dest_dir);
  g_free(db_backup);
  g_free(media_backup);
  g_free(work_dir);
}

static void
test_backup_restore_round_trip(void)
{
  gchar *work_dir = g_dir_make_tmp("philatelist-restore-XXXXXX", NULL);
  gchar *db_path = NULL;
  gchar *storage_root = NULL;
  gchar *media_subdir = NULL;
  gchar *media_file = NULL;
  gchar *dest_dir = NULL;
  PhilatelistConfig config;
  GError *error = NULL;

  g_assert_nonnull(work_dir);
  db_path = g_build_filename(work_dir, "philatelist.db", NULL);
  storage_root = g_build_filename(work_dir, "storage", NULL);
  dest_dir = g_build_filename(work_dir, "backup", NULL);

  memset(&config, 0, sizeof(config));
  config.db_backend = PHILATELIST_DB_BACKEND_SQLITE;
  config.sqlite_path = g_strdup(db_path);
  config.storage_root_dir = g_strdup(storage_root);
  config.migration_dir = g_canonicalize_filename("../migrations", g_get_current_dir());
  config.template_system_dirs = g_ptr_array_new_with_free_func(g_free);

  g_assert_true(philatelist_migrate_apply_pending(&config, NULL, &error));
  g_assert_no_error(error);

  media_subdir = g_build_filename(storage_root, "images", NULL);
  g_assert_cmpint(g_mkdir_with_parents(media_subdir, 0755), ==, 0);
  media_file = g_build_filename(media_subdir, "sample.png", NULL);
  g_assert_true(g_file_set_contents(media_file, "\x89PNG-data", -1, NULL));

  g_assert_true(philatelist_backup_create(&config, dest_dir, &error));
  g_assert_no_error(error);

  /* Simulate data loss. */
  g_assert_cmpint(g_remove(media_file), ==, 0);
  g_assert_cmpint(g_remove(db_path), ==, 0);
  g_assert_false(g_file_test(db_path, G_FILE_TEST_EXISTS));
  g_assert_false(g_file_test(media_file, G_FILE_TEST_EXISTS));

  g_assert_true(philatelist_backup_restore(&config, dest_dir, &error));
  g_assert_no_error(error);

  g_assert_true(g_file_test(db_path, G_FILE_TEST_EXISTS));
  g_assert_true(g_file_test(media_file, G_FILE_TEST_EXISTS));

  {
    gchar *contents = NULL;
    g_assert_true(g_file_get_contents(media_file, &contents, NULL, NULL));
    g_assert_cmpstr(contents, ==, "\x89PNG-data");
    g_free(contents);
  }

  g_remove(media_file);
  g_remove(db_path);
  {
    gchar *p = g_build_filename(dest_dir, "storage", "images", "sample.png", NULL);
    g_remove(p); g_free(p);
    p = g_build_filename(dest_dir, "database.db", NULL);
    g_remove(p); g_free(p);
    p = g_build_filename(dest_dir, "storage", "images", NULL);
    g_rmdir(p); g_free(p);
    p = g_build_filename(dest_dir, "storage", NULL);
    g_rmdir(p); g_free(p);
  }
  g_rmdir(dest_dir);
  g_rmdir(media_subdir);
  g_rmdir(storage_root);
  g_rmdir(work_dir);

  g_free(config.sqlite_path);
  g_free(config.storage_root_dir);
  g_free(config.migration_dir);
  g_ptr_array_unref(config.template_system_dirs);
  g_free(db_path);
  g_free(storage_root);
  g_free(media_subdir);
  g_free(media_file);
  g_free(dest_dir);
  g_free(work_dir);
}

static void
test_backup_transport_local_copies_tree(void)
{
  gchar *work_dir = g_dir_make_tmp("philatelist-transport-XXXXXX", NULL);
  gchar *src_dir = g_build_filename(work_dir, "backup", NULL);
  gchar *dest_dir = g_build_filename(work_dir, "remote", NULL);
  gchar *src_file = NULL;
  gchar *dest_file = NULL;
  gchar *remote_spec = NULL;
  GError *error = NULL;

  g_assert_cmpint(g_mkdir_with_parents(src_dir, 0755), ==, 0);
  src_file = g_build_filename(src_dir, "database.db", NULL);
  g_assert_true(g_file_set_contents(src_file, "backup-data", -1, NULL));

  /* local transport：递归复制到二级位置（如挂载的 NAS）。 */
  remote_spec = g_strconcat("local:", dest_dir, NULL);
  g_assert_true(philatelist_backup_transport(src_dir, remote_spec, &error));
  g_assert_no_error(error);

  dest_file = g_build_filename(dest_dir, "database.db", NULL);
  g_assert_true(g_file_test(dest_file, G_FILE_TEST_EXISTS));
  {
    gchar *contents = NULL;
    g_assert_true(g_file_get_contents(dest_file, &contents, NULL, NULL));
    g_assert_cmpstr(contents, ==, "backup-data");
    g_free(contents);
  }

  g_remove(dest_file);
  g_remove(src_file);
  g_rmdir(dest_dir);
  g_rmdir(src_dir);
  g_rmdir(work_dir);
  g_free(src_file);
  g_free(dest_file);
  g_free(remote_spec);
  g_free(src_dir);
  g_free(dest_dir);
  g_free(work_dir);
}

static void
test_backup_transport_rejects_unsupported(void)
{
  gchar *work_dir = g_dir_make_tmp("philatelist-transport-bad-XXXXXX", NULL);
  GError *error = NULL;

  /* 未知 transport 类型被拒。 */
  g_assert_false(philatelist_backup_transport(work_dir, "ftp:host/path", &error));
  g_assert_error(error, PHILATELIST_BACKUP_ERROR, PHILATELIST_BACKUP_ERROR_UNSUPPORTED);
  g_clear_error(&error);

  /* 缺少 ':' 的 spec 也被拒。 */
  g_assert_false(philatelist_backup_transport(work_dir, "no-colon", &error));
  g_assert_error(error, PHILATELIST_BACKUP_ERROR, PHILATELIST_BACKUP_ERROR_UNSUPPORTED);
  g_clear_error(&error);

  g_rmdir(work_dir);
  g_free(work_dir);
}

/* sftp 作为 transport 被 dispatch（§9.1）：不再报 unsupported。
 * 实际 sftp 网络传输无法在单测中验证（需远端主机/密钥），但可断言 dispatch 逻辑
 * 识别了 sftp 类型——即失败时的错误绝非 PHILATELIST_BACKUP_ERROR_UNSUPPORTED
 *（而是 g_spawn 或 sftp 自身的错误）。这保证 sftp 分支已接通。 */
static void
test_backup_transport_dispatches_sftp(void)
{
  gchar *work_dir = g_dir_make_tmp("philatelist-transport-sftp-XXXXXX", NULL);
  gchar *src_dir = NULL;
  gchar *src_file = NULL;
  GError *error = NULL;

  src_dir = g_build_filename(work_dir, "backup", NULL);
  g_assert_cmpint(g_mkdir_with_parents(src_dir, 0755), ==, 0);
  src_file = g_build_filename(src_dir, "database.db", NULL);
  g_assert_true(g_file_set_contents(src_file, "backup-data", -1, NULL));

  /* sftp:... 必然失败（无可达主机），但失败原因绝非 unsupported。 */
  g_assert_false(philatelist_backup_transport(src_dir, "sftp:nonexistent.invalid:/tmp/backup", &error));
  g_assert_nonnull(error);
  g_assert_false(g_error_matches(error,
                                 PHILATELIST_BACKUP_ERROR,
                                 PHILATELIST_BACKUP_ERROR_UNSUPPORTED));
  g_clear_error(&error);

  g_remove(src_file);
  g_rmdir(src_dir);
  g_rmdir(work_dir);
  g_free(src_file);
  g_free(src_dir);
  g_free(work_dir);
}

int
main(int argc, char **argv)
{
  g_test_init(&argc, &argv, NULL);

  g_test_add_func("/backup/create-copies-database-and-media",
                  test_backup_create_copies_database_and_media);
  g_test_add_func("/backup/restore-round-trip",
                  test_backup_restore_round_trip);
  g_test_add_func("/backup/transport-local-copies-tree",
                  test_backup_transport_local_copies_tree);
  g_test_add_func("/backup/transport-rejects-unsupported",
                  test_backup_transport_rejects_unsupported);
  g_test_add_func("/backup/transport-dispatches-sftp",
                  test_backup_transport_dispatches_sftp);

  return g_test_run();
}
