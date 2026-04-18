#include "philatelist/config.h"

#include <libconfig.h>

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
  g_free(config->template_user_override_dir);
  g_clear_pointer(&config->template_system_dirs, g_ptr_array_unref);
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

  ok = load_required_string(&parser, "server.http_listen", &config->http_listen, error) &&
       load_required_port(&parser, "server.http_port", &config->http_port, error) &&
       load_required_string(&parser, "server.gemini_listen", &config->gemini_listen, error) &&
       load_required_port(&parser, "server.gemini_port", &config->gemini_port, error) &&
       load_required_string(&parser, "server.tls_cert_file", &config->tls_cert_file, error) &&
       load_required_string(&parser, "server.tls_key_file", &config->tls_key_file, error) &&
       load_required_string(&parser, "paths.migration_dir", &config->migration_dir, error) &&
       load_required_string(&parser, "paths.storage_root_dir", &config->storage_root_dir, error);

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
    const char *value = NULL;
    int int_value = 0;
    int bool_value = 0;
    config_setting_t *dirs = config_lookup(&parser, "templates.system_dirs");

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
  }

  config_destroy(&parser);

  if (!ok) {
    philatelist_config_free(config);
    return FALSE;
  }

  *config_out = config;
  return TRUE;
}
