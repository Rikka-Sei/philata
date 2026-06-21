#include "app.h"

#include "log.h"
#include "orm_pool.h"
#include "philata/migrate.h"
#include "philata/render.h"
#include "philata/thumbnail.h"

PhilataApp *
philata_app_new(PhilataConfig *config, GError **error)
{
  PhilataApp *app = NULL;
  guint applied = 0;

  g_return_val_if_fail(config != NULL, NULL);

  philata_log_configure(philata_log_level_from_string(config->log_level),
                            config->log_to_stdout,
                            config->log_to_file,
                            config->log_to_syslog,
                            config->log_file,
                            config->log_syslog_facility);

  philata_orm_pool_init(config, config->db_pool_size > 0 ? config->db_pool_size : 10);
  philata_thumbnail_init(NULL);

  if (!philata_migrate_apply_pending(config, &applied, error)) {
    philata_log_error("Migration failed: %s", (*error)->message);
    return NULL;
  }

  if (!philata_render_configure(config, error)) {
    philata_log_error("Renderer startup failed: %s", (*error)->message);
    return NULL;
  }

  app = g_new0(PhilataApp, 1);
  app->config = config;

  app->http_server = philata_http_server_start(config, error);
  if (app->http_server == NULL) {
    if (error != NULL && *error != NULL) {
      philata_log_error("HTTP startup failed: %s", (*error)->message);
    } else {
      philata_log_error("HTTP startup failed.");
    }
    philata_render_shutdown();
    g_free(app);
    return NULL;
  }

  if (config->gemini_enabled) {
    app->gemini_server = philata_gemini_server_start(config, error);
    if (app->gemini_server == NULL) {
      if (error != NULL && *error != NULL) {
        philata_log_error("Gemini startup failed: %s", (*error)->message);
      } else {
        philata_log_error("Gemini startup failed.");
      }
      philata_http_server_stop(app->http_server);
      philata_render_shutdown();
      g_free(app);
      return NULL;
    }
  }

  philata_log_info("Philata running: HTTP %u, Gemini %s, migrations applied %u",
                       config->http_port,
                       config->gemini_enabled ? "enabled" : "disabled",
                       applied);
  return app;
}

void
philata_app_free(PhilataApp *app)
{
  if (app == NULL) return;
  philata_gemini_server_stop(app->gemini_server);
  philata_http_server_stop(app->http_server);
  philata_render_shutdown();
  philata_thumbnail_shutdown();
  philata_orm_pool_shutdown();
  philata_log_shutdown();
  g_free(app);
}
