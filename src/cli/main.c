#include <signal.h>

#include <glib.h>
#include <glib/gstdio.h>

#include "app.h"
#include "log.h"
#include "philatelist/config.h"

static volatile sig_atomic_t philatelist_stop_requested = 0;

static gchar *
default_config_path(void)
{
  const gchar *default_path = "/etc/philatelist/philatelist.ini";
  const gchar *legacy_path = "/etc/philatelist/philatelist.conf";

  if (g_file_test(default_path, G_FILE_TEST_EXISTS)) {
    return g_strdup(default_path);
  }

  if (g_file_test(legacy_path, G_FILE_TEST_EXISTS)) {
    g_message("using transitional configuration path: %s", legacy_path);
    return g_strdup(legacy_path);
  }

  return g_strdup(default_path);
}

static void
handle_signal(int signum)
{
  (void) signum;
  philatelist_stop_requested = 1;
}

int
main(int argc, char **argv)
{
  gchar *config_path = default_config_path();
  PhilatelistConfig *config = NULL;
  PhilatelistApp *app = NULL;
  GError *error = NULL;
  GOptionContext *options = NULL;
  GOptionEntry entries[] = {
    { "config", 'c', 0, G_OPTION_ARG_FILENAME, &config_path, "Path to config file", "FILE" },
    { NULL }
  };

  options = g_option_context_new(NULL);
  g_option_context_add_main_entries(options, entries, NULL);

  if (!g_option_context_parse(options, &argc, &argv, &error)) {
    philatelist_log_error("%s", error->message);
    g_clear_error(&error);
    g_option_context_free(options);
    g_free(config_path);
    return 1;
  }

  if (!philatelist_config_load_file(config_path, &config, &error)) {
    philatelist_log_error("%s", error->message);
    g_clear_error(&error);
    g_option_context_free(options);
    g_free(config_path);
    return 1;
  }

  app = philatelist_app_new(config, &error);
  if (app == NULL) {
    philatelist_config_free(config);
    g_option_context_free(options);
    g_free(config_path);
    return 1;
  }

  signal(SIGINT, handle_signal);
  signal(SIGTERM, handle_signal);

  while (!philatelist_stop_requested) {
    g_usleep(200000);
  }

  philatelist_app_free(app);
  philatelist_config_free(config);
  g_option_context_free(options);
  g_free(config_path);

  return 0;
}
