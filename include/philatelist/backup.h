#ifndef PHILATELIST_BACKUP_H
#define PHILATELIST_BACKUP_H

#include <glib.h>

#include "philatelist/config.h"

G_BEGIN_DECLS

#define PHILATELIST_BACKUP_ERROR philatelist_backup_error_quark()

typedef enum {
  PHILATELIST_BACKUP_ERROR_UNSUPPORTED,
  PHILATELIST_BACKUP_ERROR_IO
} PhilatelistBackupError;

GQuark philatelist_backup_error_quark(void);

/* Creates a self-contained backup under dest_dir: a copy of the sqlite
 * database (as database.db) plus a recursive copy of the media storage tree
 * (under storage/). Returns FALSE — leaving the operation aborted — on the
 * first failure, so a partial backup is never reported as success. */
gboolean philatelist_backup_create(const PhilatelistConfig *config,
                                   const gchar *dest_dir,
                                   GError **error);

/* Restores a backup produced by philatelist_backup_create: copies the archived
 * database back over config->sqlite_path and the archived media tree back over
 * config->storage_root_dir. Returns FALSE on the first failure. */
gboolean philatelist_backup_restore(const PhilatelistConfig *config,
                                    const gchar *backup_dir,
                                    GError **error);

/* 将已完成的备份目录复制到远程/二级位置以异地留存（§9.1）。remote_spec 形如
 * "<transport>:<target>"，transport 取：
 *   local  — 递归文件系统复制（如挂载的 NAS 路径）
 *   scp    — scp -r 到远程（user@host:/path）
 *   rsync  — rsync -a 到远程
 *   sftp   — sftp -b <batchfile> 到远程；sftp 不支持把目录作为命令行参数直接传送，
 *            故构造临时 batch 文件（含 "put -r <local> <remote>"），再以 argv 形式
 *            g_spawn 执行 sftp（不经 shell，防注入）。
 * 外部传输经 argv 数组 g_spawn（不经 shell），故 target 永不会被当作命令执行（防注入）。
 * 未知 transport 或传输失败时返回 FALSE。 */
gboolean philatelist_backup_transport(const gchar *local_backup_dir,
                                      const gchar *remote_spec,
                                      GError **error);

G_END_DECLS

#endif
