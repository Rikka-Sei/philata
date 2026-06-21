#include "philatelist/backup.h"

#include <errno.h>
#include <string.h>
#include <unistd.h>

#include <glib/gstdio.h>

GQuark
philatelist_backup_error_quark(void)
{
  return g_quark_from_static_string("philatelist-backup-error");
}

static gboolean
copy_file(const gchar *src, const gchar *dst, GError **error)
{
  gchar *contents = NULL;
  gsize length = 0;
  gboolean ok = FALSE;

  if (!g_file_get_contents(src, &contents, &length, error)) {
    return FALSE;
  }
  ok = g_file_set_contents(dst, contents, (gssize) length, error);
  g_free(contents);
  return ok;
}

static gboolean
copy_directory_recursive(const gchar *src, const gchar *dst, GError **error)
{
  GDir *dir = NULL;
  const gchar *name = NULL;

  if (g_mkdir_with_parents(dst, 0755) != 0) {
    g_set_error(error,
                PHILATELIST_BACKUP_ERROR,
                PHILATELIST_BACKUP_ERROR_IO,
                "failed to create backup directory: %s",
                dst);
    return FALSE;
  }

  dir = g_dir_open(src, 0, error);
  if (dir == NULL) {
    return FALSE;
  }

  while ((name = g_dir_read_name(dir)) != NULL) {
    gchar *src_path = g_build_filename(src, name, NULL);
    gchar *dst_path = g_build_filename(dst, name, NULL);
    gboolean ok = TRUE;

    if (g_file_test(src_path, G_FILE_TEST_IS_DIR)) {
      ok = copy_directory_recursive(src_path, dst_path, error);
    } else {
      ok = copy_file(src_path, dst_path, error);
    }

    g_free(src_path);
    g_free(dst_path);
    if (!ok) {
      g_dir_close(dir);
      return FALSE;
    }
  }

  g_dir_close(dir);
  return TRUE;
}

gboolean
philatelist_backup_create(const PhilatelistConfig *config,
                          const gchar *dest_dir,
                          GError **error)
{
  gchar *db_dest = NULL;
  gchar *media_dest = NULL;
  gboolean ok = FALSE;

  g_return_val_if_fail(config != NULL, FALSE);
  g_return_val_if_fail(dest_dir != NULL, FALSE);

  if (config->db_backend != PHILATELIST_DB_BACKEND_SQLITE) {
    g_set_error(error,
                PHILATELIST_BACKUP_ERROR,
                PHILATELIST_BACKUP_ERROR_UNSUPPORTED,
                "local file backup currently supports only the sqlite backend");
    return FALSE;
  }

  if (config->sqlite_path == NULL || config->sqlite_path[0] == '\0') {
    g_set_error(error,
                PHILATELIST_BACKUP_ERROR,
                PHILATELIST_BACKUP_ERROR_UNSUPPORTED,
                "sqlite database path is not configured");
    return FALSE;
  }

  if (g_mkdir_with_parents(dest_dir, 0755) != 0) {
    g_set_error(error,
                PHILATELIST_BACKUP_ERROR,
                PHILATELIST_BACKUP_ERROR_IO,
                "failed to create backup destination: %s",
                dest_dir);
    return FALSE;
  }

  db_dest = g_build_filename(dest_dir, "database.db", NULL);
  ok = copy_file(config->sqlite_path, db_dest, error);
  g_free(db_dest);
  if (!ok) {
    return FALSE;
  }

  if (config->storage_root_dir != NULL &&
      g_file_test(config->storage_root_dir, G_FILE_TEST_IS_DIR)) {
    media_dest = g_build_filename(dest_dir, "storage", NULL);
    ok = copy_directory_recursive(config->storage_root_dir, media_dest, error);
    g_free(media_dest);
    if (!ok) {
      return FALSE;
    }
  }

  return TRUE;
}

gboolean
philatelist_backup_restore(const PhilatelistConfig *config,
                           const gchar *backup_dir,
                           GError **error)
{
  gchar *db_src = NULL;
  gchar *media_src = NULL;
  gboolean ok = FALSE;

  g_return_val_if_fail(config != NULL, FALSE);
  g_return_val_if_fail(backup_dir != NULL, FALSE);

  if (config->db_backend != PHILATELIST_DB_BACKEND_SQLITE) {
    g_set_error(error,
                PHILATELIST_BACKUP_ERROR,
                PHILATELIST_BACKUP_ERROR_UNSUPPORTED,
                "local file restore currently supports only the sqlite backend");
    return FALSE;
  }

  if (config->sqlite_path == NULL || config->sqlite_path[0] == '\0') {
    g_set_error(error,
                PHILATELIST_BACKUP_ERROR,
                PHILATELIST_BACKUP_ERROR_UNSUPPORTED,
                "sqlite database path is not configured");
    return FALSE;
  }

  db_src = g_build_filename(backup_dir, "database.db", NULL);
  if (!g_file_test(db_src, G_FILE_TEST_EXISTS)) {
    g_set_error(error,
                PHILATELIST_BACKUP_ERROR,
                PHILATELIST_BACKUP_ERROR_IO,
                "backup is missing database.db");
    g_free(db_src);
    return FALSE;
  }
  ok = copy_file(db_src, config->sqlite_path, error);
  g_free(db_src);
  if (!ok) {
    return FALSE;
  }

  media_src = g_build_filename(backup_dir, "storage", NULL);
  if (g_file_test(media_src, G_FILE_TEST_IS_DIR) &&
      config->storage_root_dir != NULL && config->storage_root_dir[0] != '\0') {
    ok = copy_directory_recursive(media_src, config->storage_root_dir, error);
  } else {
    ok = TRUE;
  }
  g_free(media_src);
  return ok;
}

/* 将单个文件通过 sftp 上传：构造临时 batch 文件（含 "put -r <local> <remote>"），
 * 再以 argv 形式 g_spawn 执行 `sftp -b <batchfile> <target>`（不经 shell，防注入）。
 * sftp 原生不支持把本地目录作为命令行参数直接传送，故用 batch 模式的 put -r 递归上传。 */
static gboolean
run_sftp_transfer(const gchar *local_dir, const gchar *target, GError **error)
{
  gchar *batch_path = NULL;
  gchar *batch_contents = NULL;
  gint batch_fd = -1;
  gchar *argv[4];
  gint i = 0;
  gint wait_status = 0;
  gboolean spawned;
  gboolean ok = FALSE;

  /* g_file_open_tmp 在 TMPDIR 下创建并返回已打开 fd；权限 0600，避免泄露 batch 内容。 */
  batch_fd = g_file_open_tmp("philatelist-sftp-XXXXXX", &batch_path, error);
  if (batch_fd < 0) {
    return FALSE;
  }

  /* batch 内容：put -r 递归上传本地目录到远端。路径不经 shell 解释。 */
  batch_contents = g_strdup_printf("put -r %s\n", local_dir);
  {
    gsize written = 0;
    gsize total = strlen(batch_contents);
    while (written < total) {
      ssize_t n = write(batch_fd, batch_contents + written, total - written);
      if (n < 0) {
        if (errno == EINTR) {
          continue;
        }
        g_set_error(error, PHILATELIST_BACKUP_ERROR, PHILATELIST_BACKUP_ERROR_IO,
                    "failed to write sftp batch file: %s", g_strerror(errno));
        g_close(batch_fd, NULL);
        g_unlink(batch_path);
        g_free(batch_contents);
        g_free(batch_path);
        return FALSE;
      }
      written += (gsize) n;
    }
  }
  if (g_close(batch_fd, NULL) != 0) {
    g_set_error(error, PHILATELIST_BACKUP_ERROR, PHILATELIST_BACKUP_ERROR_IO,
                "failed to finalize sftp batch file: %s", batch_path);
    g_unlink(batch_path);
    g_free(batch_contents);
    g_free(batch_path);
    return FALSE;
  }
  g_free(batch_contents);

  /* argv 直传 execvp、不经 shell：target/路径绝不会被解释为命令（防注入）。 */
  argv[i++] = (gchar *) "sftp";
  argv[i++] = (gchar *) "-b";
  argv[i++] = batch_path;
  argv[i++] = (gchar *) target;
  argv[i] = NULL;

  spawned = g_spawn_sync(NULL, argv, NULL, G_SPAWN_SEARCH_PATH,
                         NULL, NULL, NULL, NULL, &wait_status, error);
  if (!spawned) {
    ok = FALSE;
  } else {
    ok = g_spawn_check_wait_status(wait_status, error);
  }

  /* 无论成败都清理临时 batch 文件。 */
  g_unlink(batch_path);
  g_free(batch_path);
  return ok;
}

static gboolean
run_transfer_command(const gchar *type, const gchar *local_dir,
                     const gchar *target, GError **error)
{
  gchar *src = NULL;
  gchar *argv[5];
  gint i = 0;
  gint wait_status = 0;
  gboolean spawned;

  /* argv 数组直传 execvp、不经 shell：target/路径绝不会被解释为命令（防注入）。 */
  if (g_strcmp0(type, "rsync") == 0) {
    src = g_strconcat(local_dir, "/", NULL); /* rsync 尾斜杠语义：复制目录内容 */
    argv[i++] = (gchar *) "rsync";
    argv[i++] = (gchar *) "-a";
    argv[i++] = src;
    argv[i++] = (gchar *) target;
  } else { /* scp */
    argv[i++] = (gchar *) "scp";
    argv[i++] = (gchar *) "-r";
    argv[i++] = (gchar *) local_dir;
    argv[i++] = (gchar *) target;
  }
  argv[i] = NULL;

  spawned = g_spawn_sync(NULL, argv, NULL, G_SPAWN_SEARCH_PATH,
                         NULL, NULL, NULL, NULL, &wait_status, error);
  g_free(src);
  if (!spawned) {
    return FALSE;
  }
  return g_spawn_check_wait_status(wait_status, error);
}

gboolean
philatelist_backup_transport(const gchar *local_backup_dir,
                             const gchar *remote_spec,
                             GError **error)
{
  const gchar *colon;
  gchar *type = NULL;
  const gchar *target = NULL;
  gboolean ok = FALSE;

  g_return_val_if_fail(local_backup_dir != NULL, FALSE);
  g_return_val_if_fail(remote_spec != NULL, FALSE);

  colon = strchr(remote_spec, ':');
  if (colon == NULL) {
    g_set_error(error, PHILATELIST_BACKUP_ERROR, PHILATELIST_BACKUP_ERROR_UNSUPPORTED,
                "传输目标须形如 'type:target'（local/scp/rsync/sftp）");
    return FALSE;
  }
  type = g_strndup(remote_spec, (gsize) (colon - remote_spec));
  target = colon + 1;

  if (g_strcmp0(type, "local") == 0) {
    ok = copy_directory_recursive(local_backup_dir, target, error);
  } else if (g_strcmp0(type, "sftp") == 0) {
    ok = run_sftp_transfer(local_backup_dir, target, error);
  } else if (g_strcmp0(type, "scp") == 0 || g_strcmp0(type, "rsync") == 0) {
    ok = run_transfer_command(type, local_backup_dir, target, error);
  } else {
    g_set_error(error, PHILATELIST_BACKUP_ERROR, PHILATELIST_BACKUP_ERROR_UNSUPPORTED,
                "不支持的备份传输方式：%s", type);
    ok = FALSE;
  }

  g_free(type);
  return ok;
}
