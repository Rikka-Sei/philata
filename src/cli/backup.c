#include <glib.h>
#include <glib/gstdio.h>

#include "log.h"
#include "philata/backup.h"
#include "philata/config.h"

static gchar *
default_config_path(void)
{
  return philata_config_default_path();
}

int
main(int argc, char **argv)
{
  gchar *config_path = default_config_path();
  gchar *remote_spec = NULL;
  PhilataConfig *config = NULL;
  GError *error = NULL;
  GOptionContext *options = NULL;
  GOptionEntry entries[] = {
    { "config", 'c', 0, G_OPTION_ARG_FILENAME, &config_path, "Path to config file", "FILE" },
    { "remote", 'r', 0, G_OPTION_ARG_STRING, &remote_spec, "异地传输目标 type:target（local/scp/rsync/sftp），仅用于 backup", "SPEC" },
    { NULL }
  };
  gint exit_code = 0;

  options = g_option_context_new("{backup|restore} DIRECTORY");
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

  if (argc < 3) {
    philata_log_error("usage: philata-backup [-c FILE] {backup|restore} DIRECTORY");
    exit_code = 1;
  } else if (g_strcmp0(argv[1], "backup") == 0) {
    if (philata_backup_create(config, argv[2], &error)) {
      philata_log_info("Backup written to %s", argv[2]);
      if (remote_spec != NULL) {
        if (philata_backup_transport(argv[2], remote_spec, &error)) {
          philata_log_info("Backup transported to %s", remote_spec);
        } else {
          exit_code = 1;
        }
      }
    } else {
      exit_code = 1;
    }
  } else if (g_strcmp0(argv[1], "restore") == 0) {
    if (philata_backup_restore(config, argv[2], &error)) {
      philata_log_info("Restored from %s", argv[2]);
    } else {
      exit_code = 1;
    }
  } else {
    philata_log_error("Unknown command: %s", argv[1]);
    exit_code = 1;
  }

  if (error != NULL) {
    philata_log_error("%s", error->message);
    g_clear_error(&error);
  }

  philata_config_free(config);
  g_option_context_free(options);
  g_free(config_path);
  g_free(remote_spec);
  return exit_code;
}
