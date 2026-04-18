#include <signal.h>

#include <glib.h>

#include "philatelist/config.h"
#include "philatelist/gemini_server.h"
#include "philatelist/http_server.h"
#include "philatelist/migrate.h"
#include "philatelist/render.h"

static volatile sig_atomic_t philatelist_stop_requested = 0;

static void
handle_signal(int signum)
{
  (void) signum;
  philatelist_stop_requested = 1;
}

int
main(int argc, char **argv)
{
  gchar *config_path = g_strdup("/etc/philatelist/philatelist.conf");
  PhilatelistConfig *config = NULL;
  PhilatelistHttpServer *http_server = NULL;
  PhilatelistGeminiServer *gemini_server = NULL;
  GError *error = NULL;
  GOptionContext *options = NULL;
  GOptionEntry entries[] = {
    { "config", 'c', 0, G_OPTION_ARG_FILENAME, &config_path, "Path to config file", "FILE" },
    { NULL }
  };
  guint applied_count = 0;
  gint exit_code = 0;

  options = g_option_context_new(NULL);
  g_option_context_add_main_entries(options, entries, NULL);

  if (!g_option_context_parse(options, &argc, &argv, &error)) {
    g_printerr("%s\n", error->message);
    g_clear_error(&error);
    g_option_context_free(options);
    g_free(config_path);
    return 1;
  }

  if (!philatelist_config_load_file(config_path, &config, &error)) {
    g_printerr("%s\n", error->message);
    g_clear_error(&error);
    g_option_context_free(options);
    g_free(config_path);
    return 1;
  }

  if (!philatelist_migrate_apply_pending(config, &applied_count, &error)) {
    g_printerr("Migration failed: %s\n", error->message);
    g_clear_error(&error);
    philatelist_config_free(config);
    g_option_context_free(options);
    g_free(config_path);
    return 1;
  }

  if (!philatelist_render_configure(config, &error)) {
    g_printerr("Renderer startup failed: %s\n", error->message);
    g_clear_error(&error);
    philatelist_config_free(config);
    g_option_context_free(options);
    g_free(config_path);
    return 1;
  }

  http_server = philatelist_http_server_start(config, &error);
  if (http_server == NULL) {
    g_printerr("HTTP startup failed: %s\n", error->message);
    g_clear_error(&error);
    philatelist_render_shutdown();
    philatelist_config_free(config);
    g_option_context_free(options);
    g_free(config_path);
    return 1;
  }

  gemini_server = philatelist_gemini_server_start(config, &error);
  if (gemini_server == NULL) {
    g_printerr("Gemini startup failed: %s\n", error->message);
    g_clear_error(&error);
    philatelist_http_server_stop(http_server);
    philatelist_render_shutdown();
    philatelist_config_free(config);
    g_option_context_free(options);
    g_free(config_path);
    return 1;
  }

  signal(SIGINT, handle_signal);
  signal(SIGTERM, handle_signal);

  g_print("Philatelist running: HTTP %u, Gemini %u, migrations applied %u\n",
          config->http_port,
          config->gemini_port,
          applied_count);

  while (!philatelist_stop_requested) {
    g_usleep(200000);
  }

  philatelist_gemini_server_stop(gemini_server);
  philatelist_http_server_stop(http_server);
  philatelist_render_shutdown();
  philatelist_config_free(config);
  g_option_context_free(options);
  g_free(config_path);

  return exit_code;
}
