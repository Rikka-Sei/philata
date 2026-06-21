#include "philatelist/config.h"

#include <libconfig.h>

gchar *
philatelist_config_default_path(void)
{
  return g_strdup("/etc/philatelist/philatelist.conf");
}

static void
init_template_defaults(PhilatelistConfig *config)
{
  config->template_system_dirs = g_ptr_array_new_with_free_func(g_free);
  config->template_prefer_embedded = FALSE;
  config->template_compiled_cache_enabled = TRUE;
  config->template_render_cache_enabled = TRUE;
  config->template_render_cache_entries = 256;
  config->template_render_cache_ttl_sec = 60;
}

static void
init_limit_defaults(PhilatelistConfig *config)
{
  config->limits.request_body_bytes = PHILATELIST_DEFAULT_REQUEST_BODY_BYTES;
  config->limits.upload_file_bytes = PHILATELIST_DEFAULT_UPLOAD_FILE_BYTES;
  config->limits.form_field_bytes = PHILATELIST_DEFAULT_FORM_FIELD_BYTES;
  config->limits.multipart_file_count = PHILATELIST_DEFAULT_MULTIPART_FILE_COUNT;
  config->limits.comment_rate_capacity = PHILATELIST_DEFAULT_COMMENT_RATE_CAPACITY;
  config->limits.comment_rate_window_sec = PHILATELIST_DEFAULT_COMMENT_RATE_WINDOW_SEC;
  config->limits.login_rate_capacity = PHILATELIST_DEFAULT_LOGIN_RATE_CAPACITY;
  config->limits.login_rate_window_sec = PHILATELIST_DEFAULT_LOGIN_RATE_WINDOW_SEC;
  config->limits.share_rate_capacity = PHILATELIST_DEFAULT_SHARE_RATE_CAPACITY;
  config->limits.share_rate_window_sec = PHILATELIST_DEFAULT_SHARE_RATE_WINDOW_SEC;
  config->limits.search_page_size = PHILATELIST_DEFAULT_SEARCH_PAGE_SIZE;
}

static void
init_database_defaults(PhilatelistConfig *config)
{
  config->db_pool_size = 10;
}

static void
init_logging_defaults(PhilatelistConfig *config)
{
  /* Remaining fields are zeroed by g_new0: file/syslog off, info level. */
  config->log_to_stdout = TRUE;
}

static void
init_image_defaults(PhilatelistConfig *config)
{
  PhilatelistImageFormat format = PHILATELIST_IMAGE_FORMAT_JPEG;

  config->http_thumbnail_formats = g_array_new(FALSE, FALSE, sizeof(PhilatelistImageFormat));
  config->gemini_thumbnail_formats = g_array_new(FALSE, FALSE, sizeof(PhilatelistImageFormat));

  format = PHILATELIST_IMAGE_FORMAT_WEBP;
  g_array_append_val(config->http_thumbnail_formats, format);
  format = PHILATELIST_IMAGE_FORMAT_JPEG;
  g_array_append_val(config->http_thumbnail_formats, format);
  format = PHILATELIST_IMAGE_FORMAT_PNG;
  g_array_append_val(config->http_thumbnail_formats, format);

  format = PHILATELIST_IMAGE_FORMAT_JPEG;
  g_array_append_val(config->gemini_thumbnail_formats, format);
  format = PHILATELIST_IMAGE_FORMAT_PNG;
  g_array_append_val(config->gemini_thumbnail_formats, format);
}

static gboolean
load_required_string(config_t *parser,
                     const gchar *path,
                     gchar **out,
                     GError **error)
{
  const char *value = NULL;

  if (!config_lookup_string(parser, path, &value) || value == NULL || value[0] == '\0') {
    g_set_error(error,
                PHILATELIST_CONFIG_ERROR,
                PHILATELIST_CONFIG_ERROR_MISSING_KEY,
                "missing required config key: %s",
                path);
    return FALSE;
  }

  *out = g_strdup(value);
  return TRUE;
}

static gboolean
load_required_port(config_t *parser,
                   const gchar *path,
                   guint *out,
                   GError **error)
{
  int value = 0;

  if (!config_lookup_int(parser, path, &value)) {
    g_set_error(error,
                PHILATELIST_CONFIG_ERROR,
                PHILATELIST_CONFIG_ERROR_MISSING_KEY,
                "missing required config key: %s",
                path);
    return FALSE;
  }

  if (value < 1 || value > 65535) {
    g_set_error(error,
                PHILATELIST_CONFIG_ERROR,
                PHILATELIST_CONFIG_ERROR_INVALID_VALUE,
                "invalid port value for key: %s",
                path);
    return FALSE;
  }

  *out = (guint) value;
  return TRUE;
}

static gboolean
load_optional_string(config_t *parser,
                    const gchar *path,
                    gchar **out,
                    GError **error)
{
  const char *value = NULL;

  if (!config_lookup_string(parser, path, &value) || value == NULL || value[0] == '\0') {
    return FALSE;
  }

  *out = g_strdup(value);
  return TRUE;
}

static gboolean
load_optional_port(config_t *parser,
                  const gchar *path,
                  guint *out,
                  GError **error)
{
  int value = 0;

  if (!config_lookup_int(parser, path, &value)) {
    return FALSE;
  }

  if (value < 1 || value > 65535) {
    g_set_error(error,
                PHILATELIST_CONFIG_ERROR,
                PHILATELIST_CONFIG_ERROR_INVALID_VALUE,
                "invalid port value for key: %s",
                path);
    return FALSE;
  }

  *out = (guint) value;
  return TRUE;
}

static gboolean
load_optional_positive_int64(config_t *parser,
                            const gchar *path,
                            gint64 *out,
                            GError **error)
{
  int value = 0;

  if (!config_lookup_int(parser, path, &value)) {
    return TRUE;
  }

  if (value <= 0) {
    g_set_error(error,
                PHILATELIST_CONFIG_ERROR,
                PHILATELIST_CONFIG_ERROR_INVALID_VALUE,
                "invalid value for key: %s",
                path);
    return FALSE;
  }

  *out = (gint64) value;
  return TRUE;
}

static gboolean
load_optional_nonnegative_int64(config_t *parser,
                                const gchar *path,
                                gint64 *out,
                                GError **error)
{
  int value = 0;

  if (!config_lookup_int(parser, path, &value)) {
    return TRUE;
  }

  if (value < 0) {
    g_set_error(error,
                PHILATELIST_CONFIG_ERROR,
                PHILATELIST_CONFIG_ERROR_INVALID_VALUE,
                "invalid value for key: %s",
                path);
    return FALSE;
  }

  *out = (gint64) value;
  return TRUE;
}

static gboolean
configure_gemini_server(config_t *parser,
                       PhilatelistConfig *config,
                       GError **error)
{
  gboolean has_gemini_listen = FALSE;
  gboolean has_gemini_port = FALSE;
  gboolean has_tls_cert = FALSE;
  gboolean has_tls_key = FALSE;

  has_gemini_listen = load_optional_string(parser, "server.gemini_listen", &config->gemini_listen, NULL);
  has_gemini_port = load_optional_port(parser, "server.gemini_port", &config->gemini_port, NULL);
  has_tls_cert = load_optional_string(parser, "server.tls_cert_file", &config->tls_cert_file, NULL);
  has_tls_key = load_optional_string(parser, "server.tls_key_file", &config->tls_key_file, NULL);

  if (has_gemini_listen || has_gemini_port || has_tls_cert || has_tls_key) {
    if (!has_gemini_listen) {
      g_set_error(error,
                  PHILATELIST_CONFIG_ERROR,
                  PHILATELIST_CONFIG_ERROR_MISSING_KEY,
                  "missing required config key: server.gemini_listen");
      return FALSE;
    }
    if (!has_gemini_port) {
      g_set_error(error,
                  PHILATELIST_CONFIG_ERROR,
                  PHILATELIST_CONFIG_ERROR_MISSING_KEY,
                  "missing required config key: server.gemini_port");
      return FALSE;
    }
    if (!has_tls_cert) {
      g_set_error(error,
                  PHILATELIST_CONFIG_ERROR,
                  PHILATELIST_CONFIG_ERROR_MISSING_KEY,
                  "missing required config key: server.tls_cert_file");
      return FALSE;
    }
    if (!has_tls_key) {
      g_set_error(error,
                  PHILATELIST_CONFIG_ERROR,
                  PHILATELIST_CONFIG_ERROR_MISSING_KEY,
                  "missing required config key: server.tls_key_file");
      return FALSE;
    }
    config->gemini_enabled = TRUE;
  } else {
    config->gemini_enabled = FALSE;
  }

  return TRUE;
}

GQuark
philatelist_config_error_quark(void)
{
  return g_quark_from_static_string("philatelist-config-error");
}

void
philatelist_config_free(PhilatelistConfig *config)
{
  if (config == NULL) {
    return;
  }

  g_free(config->http_listen);
  g_free(config->tls_cert_file);
  g_free(config->tls_key_file);
  g_free(config->gemini_listen);
  g_free(config->sqlite_path);
  g_free(config->mariadb_host);
  g_free(config->mariadb_database);
  g_free(config->mariadb_user);
  g_free(config->mariadb_password);
  g_free(config->migration_dir);
  g_free(config->storage_root_dir);
  g_free(config->locale_dir);
  g_clear_pointer(&config->http_thumbnail_formats, g_array_unref);
  g_clear_pointer(&config->gemini_thumbnail_formats, g_array_unref);
  g_free(config->template_user_override_dir);
  g_clear_pointer(&config->template_system_dirs, g_ptr_array_unref);
  g_free(config->log_level);
  g_free(config->log_file);
  g_free(config->log_syslog_facility);
  g_free(config);
}

gboolean
philatelist_config_load_file(const gchar *path,
                             PhilatelistConfig **config_out,
                             GError **error)
{
  config_t parser;
  const char *backend = NULL;
  PhilatelistConfig *config = NULL;
  gboolean ok = FALSE;

  g_return_val_if_fail(path != NULL, FALSE);
  g_return_val_if_fail(config_out != NULL, FALSE);

  *config_out = NULL;

  config_init(&parser);
  if (!config_read_file(&parser, path)) {
    g_set_error(error,
                PHILATELIST_CONFIG_ERROR,
                PHILATELIST_CONFIG_ERROR_PARSE,
                "%s:%d: %s",
                config_error_file(&parser) != NULL ? config_error_file(&parser) : path,
                config_error_line(&parser),
                config_error_text(&parser));
    config_destroy(&parser);
    return FALSE;
  }

  config = g_new0(PhilatelistConfig, 1);
  init_template_defaults(config);
  init_limit_defaults(config);
  init_database_defaults(config);
  init_logging_defaults(config);
  init_image_defaults(config);

  ok = load_required_string(&parser, "server.http_listen", &config->http_listen, error) &&
       load_required_port(&parser, "server.http_port", &config->http_port, error) &&
       load_required_string(&parser, "paths.migration_dir", &config->migration_dir, error) &&
       load_required_string(&parser, "paths.storage_root_dir", &config->storage_root_dir, error);

  if (ok) {
    ok = configure_gemini_server(&parser, config, error);
  }
  if (ok) {
    int bool_value = 0;
    if (config_lookup_bool(&parser, "server.cookie_secure", &bool_value)) {
      config->cookie_secure = bool_value != 0;
    }
  }

  if (!ok) {
    config_destroy(&parser);
    philatelist_config_free(config);
    return FALSE;
  }

  if (!config_lookup_string(&parser, "database.backend", &backend) || backend == NULL) {
    g_set_error(error,
                PHILATELIST_CONFIG_ERROR,
                PHILATELIST_CONFIG_ERROR_MISSING_KEY,
                "missing required config key: database.backend");
    config_destroy(&parser);
    philatelist_config_free(config);
    return FALSE;
  }

  if (g_strcmp0(backend, "sqlite") == 0) {
    config->db_backend = PHILATELIST_DB_BACKEND_SQLITE;
    ok = load_required_string(&parser, "database.sqlite_path", &config->sqlite_path, error);
  } else if (g_strcmp0(backend, "mariadb") == 0) {
    config->db_backend = PHILATELIST_DB_BACKEND_MARIADB;
    ok = load_required_string(&parser, "database.host", &config->mariadb_host, error) &&
         load_required_port(&parser, "database.port", &config->mariadb_port, error) &&
         load_required_string(&parser, "database.database", &config->mariadb_database, error) &&
         load_required_string(&parser, "database.user", &config->mariadb_user, error) &&
         load_required_string(&parser, "database.password", &config->mariadb_password, error);
  } else {
    g_set_error(error,
                PHILATELIST_CONFIG_ERROR,
                PHILATELIST_CONFIG_ERROR_INVALID_VALUE,
                "unsupported database backend: %s",
                backend);
    ok = FALSE;
  }
  if (ok) {
    gint64 pool_size = 0;
    if (!load_optional_positive_int64(&parser, "database.pool_size", &pool_size, error)) {
      ok = FALSE;
    } else if (pool_size > 0) {
      config->db_pool_size = (guint) pool_size;
    }
  }

  if (ok) {
    const char *locale_dir_value = NULL;
    const char *level_value = NULL;
    config_setting_t *targets = config_lookup(&parser, "logging.targets");

    /* UI 翻译目录（§5.5），可选；默认相对路径 locale，生产可配为绝对路径。 */
    config->locale_dir = g_strdup(
        config_lookup_string(&parser, "paths.locale_dir", &locale_dir_value) == CONFIG_TRUE
            && locale_dir_value != NULL
        ? locale_dir_value
        : "locale");

    if (config_lookup_string(&parser, "logging.level", &level_value) && level_value != NULL) {
      if (g_strcmp0(level_value, "error") != 0 &&
          g_strcmp0(level_value, "warn") != 0 &&
          g_strcmp0(level_value, "info") != 0 &&
          g_strcmp0(level_value, "debug") != 0) {
        g_set_error(error,
                    PHILATELIST_CONFIG_ERROR,
                    PHILATELIST_CONFIG_ERROR_INVALID_VALUE,
                    "invalid logging.level: %s",
                    level_value);
        ok = FALSE;
      } else {
        config->log_level = g_strdup(level_value);
      }
    }

    if (ok && targets != NULL) {
      int length = config_setting_length(targets);

      config->log_to_stdout = FALSE;
      for (int i = 0; i < length; i++) {
        const char *target_name = config_setting_get_string_elem(targets, i);

        if (target_name == NULL) {
          continue;
        }

        if (g_strcmp0(target_name, "stdout") == 0) {
          config->log_to_stdout = TRUE;
        } else if (g_strcmp0(target_name, "file") == 0) {
          config->log_to_file = TRUE;
        } else if (g_strcmp0(target_name, "syslog") == 0) {
          config->log_to_syslog = TRUE;
        } else {
          g_set_error(error,
                      PHILATELIST_CONFIG_ERROR,
                      PHILATELIST_CONFIG_ERROR_INVALID_VALUE,
                      "unsupported logging target: %s",
                      target_name);
          ok = FALSE;
          break;
        }
      }
    }

    if (ok) {
      const char *file_value = NULL;
      const char *facility_value = NULL;

      if (config_lookup_string(&parser, "logging.file", &file_value) && file_value != NULL) {
        config->log_file = g_strdup(file_value);
      }
      if (config_lookup_string(&parser, "logging.syslog_facility", &facility_value) &&
          facility_value != NULL) {
        config->log_syslog_facility = g_strdup(facility_value);
      }
    }
  }

  if (ok) {
    const char *value = NULL;
    int int_value = 0;
    int bool_value = 0;
    config_setting_t *dirs = config_lookup(&parser, "templates.system_dirs");
    config_setting_t *http_formats = config_lookup(&parser, "images.http_thumbnail_formats");
    config_setting_t *gemini_formats = config_lookup(&parser, "images.gemini_thumbnail_formats");

    if (config_lookup_string(&parser, "templates.user_override_dir", &value) && value != NULL) {
      config->template_user_override_dir = g_strdup(value);
    }

    if (dirs != NULL) {
      int length = config_setting_length(dirs);

      for (int i = 0; i < length; i++) {
        const char *dir_value = config_setting_get_string_elem(dirs, i);

        if (dir_value != NULL && dir_value[0] != '\0') {
          g_ptr_array_add(config->template_system_dirs, g_strdup(dir_value));
        }
      }
    }

    if (config_lookup_bool(&parser, "templates.prefer_embedded", &bool_value)) {
      config->template_prefer_embedded = bool_value != 0;
    }

    if (config_lookup_bool(&parser, "templates.compiled_cache_enabled", &bool_value)) {
      config->template_compiled_cache_enabled = bool_value != 0;
    }

    if (config_lookup_bool(&parser, "templates.render_cache_enabled", &bool_value)) {
      config->template_render_cache_enabled = bool_value != 0;
    }

    if (config_lookup_int(&parser, "templates.render_cache_entries", &int_value)) {
      if (int_value < 0) {
        g_set_error(error,
                    PHILATELIST_CONFIG_ERROR,
                    PHILATELIST_CONFIG_ERROR_INVALID_VALUE,
                    "templates.render_cache_entries must be >= 0");
        ok = FALSE;
      } else {
        config->template_render_cache_entries = (guint) int_value;
      }
    }

    if (ok && config_lookup_int(&parser, "templates.render_cache_ttl_sec", &int_value)) {
      if (int_value < 0) {
        g_set_error(error,
                    PHILATELIST_CONFIG_ERROR,
                    PHILATELIST_CONFIG_ERROR_INVALID_VALUE,
                    "templates.render_cache_ttl_sec must be >= 0");
        ok = FALSE;
      } else {
        config->template_render_cache_ttl_sec = (guint) int_value;
      }
    }

    if (ok) {
      gint64 request_limit = 0;
      gint64 upload_file_limit = 0;
      gint64 form_field_limit = 0;
      gint64 file_count_limit = 0;
      gint64 comment_rate_capacity = 0;
      gint64 comment_rate_window = 0;
      gint64 login_rate_capacity = -1;
      gint64 login_rate_window = 0;
      gint64 share_rate_capacity = -1;
      gint64 share_rate_window = 0;
      gint64 search_page_size = 0;

      if (!load_optional_positive_int64(&parser,
                                       "limits.request_body_bytes",
                                       &request_limit,
                                       error)) {
        ok = FALSE;
      }

      if (!load_optional_positive_int64(&parser,
                                       "limits.upload_file_bytes",
                                       &upload_file_limit,
                                       error)) {
        ok = FALSE;
      }

      if (!load_optional_positive_int64(&parser,
                                       "limits.form_field_bytes",
                                       &form_field_limit,
                                       error)) {
        ok = FALSE;
      }

      if (!load_optional_positive_int64(&parser,
                                       "limits.multipart_file_count",
                                       &file_count_limit,
                                       error)) {
        ok = FALSE;
      }

      if (!load_optional_positive_int64(&parser,
                                       "limits.comment_rate_capacity",
                                       &comment_rate_capacity,
                                       error)) {
        ok = FALSE;
      }

      if (!load_optional_positive_int64(&parser,
                                       "limits.comment_rate_window_sec",
                                       &comment_rate_window,
                                       error)) {
        ok = FALSE;
      }
      if (!load_optional_nonnegative_int64(&parser,
                                       "limits.login_rate_capacity",
                                       &login_rate_capacity,
                                       error)) {
        ok = FALSE;
      }
      if (!load_optional_positive_int64(&parser,
                                       "limits.login_rate_window_sec",
                                       &login_rate_window,
                                       error)) {
        ok = FALSE;
      }
      if (!load_optional_nonnegative_int64(&parser,
                                       "limits.share_rate_capacity",
                                       &share_rate_capacity,
                                       error)) {
        ok = FALSE;
      }
      if (!load_optional_positive_int64(&parser,
                                       "limits.share_rate_window_sec",
                                       &share_rate_window,
                                       error)) {
        ok = FALSE;
      }
      if (!load_optional_positive_int64(&parser,
                                       "limits.search_page_size",
                                       &search_page_size,
                                       error)) {
        ok = FALSE;
      }

      if (ok) {
        if (request_limit > 0) {
          config->limits.request_body_bytes = (gsize) request_limit;
        }

        if (upload_file_limit > 0) {
          config->limits.upload_file_bytes = (gsize) upload_file_limit;
        }

        if (form_field_limit > 0) {
          config->limits.form_field_bytes = (gsize) form_field_limit;
        }

        if (file_count_limit > 0) {
          config->limits.multipart_file_count = (guint) file_count_limit;
        }

        if (comment_rate_capacity > 0) {
          config->limits.comment_rate_capacity = (guint) comment_rate_capacity;
        }

        if (comment_rate_window > 0) {
          config->limits.comment_rate_window_sec = (guint) comment_rate_window;
        }
        if (login_rate_capacity >= 0) {
          config->limits.login_rate_capacity = (guint) login_rate_capacity;
        }
        if (login_rate_window > 0) {
          config->limits.login_rate_window_sec = (guint) login_rate_window;
        }
        if (share_rate_capacity >= 0) {
          config->limits.share_rate_capacity = (guint) share_rate_capacity;
        }
        if (share_rate_window > 0) {
          config->limits.share_rate_window_sec = (guint) share_rate_window;
        }
        if (search_page_size > 0) {
          config->limits.search_page_size = (guint) search_page_size;
        }
      }
    }

    if (ok && http_formats != NULL) {
      int length = config_setting_length(http_formats);
      g_array_set_size(config->http_thumbnail_formats, 0);

      for (int i = 0; i < length; i++) {
        const char *format_name = config_setting_get_string_elem(http_formats, i);
        PhilatelistImageFormat format;

        if (format_name == NULL) {
          continue;
        }

        if (g_strcmp0(format_name, "jpg") == 0 || g_strcmp0(format_name, "jpeg") == 0) {
          format = PHILATELIST_IMAGE_FORMAT_JPEG;
        } else if (g_strcmp0(format_name, "png") == 0) {
          format = PHILATELIST_IMAGE_FORMAT_PNG;
        } else if (g_strcmp0(format_name, "webp") == 0) {
          format = PHILATELIST_IMAGE_FORMAT_WEBP;
        } else {
          g_set_error(error,
                      PHILATELIST_CONFIG_ERROR,
                      PHILATELIST_CONFIG_ERROR_INVALID_VALUE,
                      "unsupported image format in images.http_thumbnail_formats: %s",
                      format_name);
          ok = FALSE;
          break;
        }

        g_array_append_val(config->http_thumbnail_formats, format);
      }
    }

    if (ok && gemini_formats != NULL) {
      int length = config_setting_length(gemini_formats);
      g_array_set_size(config->gemini_thumbnail_formats, 0);

      for (int i = 0; i < length; i++) {
        const char *format_name = config_setting_get_string_elem(gemini_formats, i);
        PhilatelistImageFormat format;

        if (format_name == NULL) {
          continue;
        }

        if (g_strcmp0(format_name, "jpg") == 0 || g_strcmp0(format_name, "jpeg") == 0) {
          format = PHILATELIST_IMAGE_FORMAT_JPEG;
        } else if (g_strcmp0(format_name, "png") == 0) {
          format = PHILATELIST_IMAGE_FORMAT_PNG;
        } else if (g_strcmp0(format_name, "webp") == 0) {
          format = PHILATELIST_IMAGE_FORMAT_WEBP;
        } else {
          g_set_error(error,
                      PHILATELIST_CONFIG_ERROR,
                      PHILATELIST_CONFIG_ERROR_INVALID_VALUE,
                      "unsupported image format in images.gemini_thumbnail_formats: %s",
                      format_name);
          ok = FALSE;
          break;
        }

        g_array_append_val(config->gemini_thumbnail_formats, format);
      }
    }
  }

  /* 备份功能开关（§9.1）：backup.enabled，bool，默认 FALSE。
   * 仅控制管理界面是否暴露备份入口；CLI 备份不受此开关影响。 */
  if (ok) {
    int backup_bool = 0;
    if (config_lookup_bool(&parser, "backup.enabled", &backup_bool)) {
      config->backup_enabled = backup_bool != 0;
    }
  }

  config_destroy(&parser);

  if (!ok) {
    philatelist_config_free(config);
    return FALSE;
  }

  *config_out = config;
  return TRUE;
}
