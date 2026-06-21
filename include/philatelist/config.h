#ifndef PHILATELIST_CONFIG_H
#define PHILATELIST_CONFIG_H

#include <glib.h>
#include "philatelist/limits.h"

G_BEGIN_DECLS

#define PHILATELIST_CONFIG_ERROR philatelist_config_error_quark()

typedef enum {
  PHILATELIST_DB_BACKEND_SQLITE,
  PHILATELIST_DB_BACKEND_MARIADB
} PhilatelistDbBackend;

typedef enum {
  PHILATELIST_IMAGE_FORMAT_JPEG,
  PHILATELIST_IMAGE_FORMAT_PNG,
  PHILATELIST_IMAGE_FORMAT_WEBP
} PhilatelistImageFormat;

typedef enum {
  PHILATELIST_CONFIG_ERROR_PARSE,
  PHILATELIST_CONFIG_ERROR_MISSING_KEY,
  PHILATELIST_CONFIG_ERROR_INVALID_VALUE
} PhilatelistConfigError;

typedef struct {
  gchar *http_listen;
  guint http_port;
  gchar *gemini_listen;
  guint gemini_port;
  gboolean gemini_enabled;
  gchar *tls_cert_file;
  gboolean cookie_secure;  /* Set-Cookie 是否带 Secure 标志；HTTPS/TLS 部署应开启（§6） */
  gchar *tls_key_file;
  PhilatelistDbBackend db_backend;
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
  PhilatelistLimits limits;
  gchar *log_level;
  gboolean log_to_stdout;
  gboolean log_to_file;
  gboolean log_to_syslog;
  gchar *log_file;
  gchar *log_syslog_facility;
  gboolean backup_enabled;  /* 是否在管理界面启用备份功能（§9.1）；默认 FALSE，需显式开启 */
} PhilatelistConfig;

gchar *philatelist_config_default_path(void);

GQuark philatelist_config_error_quark(void);

gboolean philatelist_config_load_file(const gchar *path,
                                      PhilatelistConfig **config,
                                      GError **error);

void philatelist_config_free(PhilatelistConfig *config);

G_END_DECLS

#endif
