#include "app.h"

#include "log.h"
#include "orm_pool.h"
#include "philatelist/migrate.h"
#include "philatelist/render.h"
#include "philatelist/thumbnail.h"

PhilatelistApp *
philatelist_app_new(PhilatelistConfig *config, GError **error)
{
  PhilatelistApp *app = NULL;
  guint applied = 0;

  g_return_val_if_fail(config != NULL, NULL);

  philatelist_log_configure(philatelist_log_level_from_string(config->log_level),
                            config->log_to_stdout,
                            config->log_to_file,
                            config->log_to_syslog,
                            config->log_file,
                            config->log_syslog_facility);

  philatelist_orm_pool_init(config, config->db_pool_size > 0 ? config->db_pool_size : 10);
  philatelist_thumbnail_init(NULL);

  if (!philatelist_migrate_apply_pending(config, &applied, error)) {
    philatelist_log_error("Migration failed: %s", (*error)->message);
    return NULL;
  }

  if (!philatelist_render_configure(config, error)) {
    philatelist_log_error("Renderer startup failed: %s", (*error)->message);
    return NULL;
  }

  app = g_new0(PhilatelistApp, 1);
  app->config = config;

  app->http_server = philatelist_http_server_start(config, error);
  if (app->http_server == NULL) {
    if (error != NULL && *error != NULL) {
      philatelist_log_error("HTTP startup failed: %s", (*error)->message);
    } else {
      philatelist_log_error("HTTP startup failed.");
    }
    philatelist_render_shutdown();
    g_free(app);
    return NULL;
  }

  if (config->gemini_enabled) {
    app->gemini_server = philatelist_gemini_server_start(config, error);
    if (app->gemini_server == NULL) {
      if (error != NULL && *error != NULL) {
        philatelist_log_error("Gemini startup failed: %s", (*error)->message);
      } else {
        philatelist_log_error("Gemini startup failed.");
      }
      philatelist_http_server_stop(app->http_server);
      philatelist_render_shutdown();
      g_free(app);
      return NULL;
    }
  }

  philatelist_log_info("Philatelist running: HTTP %u, Gemini %s, migrations applied %u",
                       config->http_port,
                       config->gemini_enabled ? "enabled" : "disabled",
                       applied);
  return app;
}

void
philatelist_app_free(PhilatelistApp *app)
{
  if (app == NULL) return;
  philatelist_gemini_server_stop(app->gemini_server);
  philatelist_http_server_stop(app->http_server);
  philatelist_render_shutdown();
  philatelist_thumbnail_shutdown();
  philatelist_orm_pool_shutdown();
  philatelist_log_shutdown();
  g_free(app);
}
