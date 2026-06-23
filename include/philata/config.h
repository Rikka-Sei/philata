#ifndef PHILATA_CONFIG_H
#define PHILATA_CONFIG_H

#include <glib.h>
#include "philata/limits.h"

G_BEGIN_DECLS

#define PHILATA_CONFIG_ERROR philata_config_error_quark()

typedef enum {
  PHILATA_DB_BACKEND_SQLITE,
  PHILATA_DB_BACKEND_MARIADB
} PhilataDbBackend;

typedef enum {
  PHILATA_IMAGE_FORMAT_JPEG,
  PHILATA_IMAGE_FORMAT_PNG,
  PHILATA_IMAGE_FORMAT_WEBP
} PhilataImageFormat;

typedef enum {
  PHILATA_CONFIG_ERROR_PARSE,
  PHILATA_CONFIG_ERROR_MISSING_KEY,
  PHILATA_CONFIG_ERROR_INVALID_VALUE
} PhilataConfigError;

typedef struct {
  gchar *http_listen;
  guint http_port;
  gchar *gemini_listen;
  guint gemini_port;
  gboolean gemini_enabled;
  gchar *tls_cert_file;
  gboolean cookie_secure;  /* Set-Cookie 是否带 Secure 标志；HTTPS/TLS 部署应开启（§6） */
  guint session_ttl_sec;   /* 会话有效期秒数：同时驱动 DB 会话过期与 Cookie Max-Age（§3.2，避免硬编码） */
  gchar *tls_key_file;
  PhilataDbBackend db_backend;
  gchar *sqlite_path;
  gchar *mariadb_host;
  guint mariadb_port;
  gchar *mariadb_database;
  gchar *mariadb_user;
  gchar *mariadb_password;
  guint db_pool_size;
  gchar *storage_root_dir;
  gchar *migration_dir;
  gchar *locale_dir;
  GArray *http_thumbnail_formats;
  GArray *gemini_thumbnail_formats;
  gchar *template_user_override_dir;
  GPtrArray *template_system_dirs;
  gboolean template_prefer_embedded;
  gboolean template_compiled_cache_enabled;
  gboolean template_render_cache_enabled;
  guint template_render_cache_entries;
  guint template_render_cache_ttl_sec;
  PhilataLimits limits;
  gchar *log_level;
  gboolean log_to_stdout;
  gboolean log_to_file;
  gboolean log_to_syslog;
  gchar *log_file;
  gchar *log_syslog_facility;
  gboolean backup_enabled;  /* 是否在管理界面启用备份功能（§9.1）；默认 FALSE，需显式开启 */
} PhilataConfig;

gchar *philata_config_default_path(void);

GQuark philata_config_error_quark(void);

gboolean philata_config_load_file(const gchar *path,
                                      PhilataConfig **config,
                                      GError **error);

void philata_config_free(PhilataConfig *config);

G_END_DECLS

#endif
