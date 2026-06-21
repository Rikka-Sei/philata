#include <signal.h>

#include <glib.h>
#include <glib/gstdio.h>

#include "app.h"
#include "log.h"
#include "philata/config.h"

static volatile sig_atomic_t philata_stop_requested = 0;

static gchar *
default_config_path(void)
{
  return philata_config_default_path();
}

static void
handle_signal(int signum)
{
  (void) signum;
  philata_stop_requested = 1;
}

int
main(int argc, char **argv)
{
  gchar *config_path = default_config_path();
  PhilataConfig *config = NULL;
  PhilataApp *app = NULL;
  GError *error = NULL;
  GOptionContext *options = NULL;
  GOptionEntry entries[] = {
    { "config", 'c', 0, G_OPTION_ARG_FILENAME, &config_path, "Path to config file", "FILE" },
    { NULL }
  };

  options = g_option_context_new(NULL);
  g_option_context_add_main_entries(options, entries, NULL);

  if (!g_option_context_parse(options, &argc, &argv, &error)) {
    philata_log_error("%s", error->message);
    g_clear_error(&error);
    g_option_context_free(options);
    g_free(config_path);
    return 1;
  }

  if (!philata_config_load_file(config_path, &config, &error)) {
    philata_log_error("%s", error->message);
    g_clear_error(&error);
    g_option_context_free(options);
    g_free(config_path);
    return 1;
  }

  app = philata_app_new(config, &error);
  if (app == NULL) {
    philata_config_free(config);
    g_option_context_free(options);
    g_free(config_path);
    return 1;
  }

  signal(SIGINT, handle_signal);
  signal(SIGTERM, handle_signal);

  while (!philata_stop_requested) {
    g_usleep(200000);
  }

  philata_app_free(app);
  philata_config_free(config);
  g_option_context_free(options);
  g_free(config_path);

  return 0;
}
