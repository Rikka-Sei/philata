#include <glib.h>
#include <glib/gstdio.h>

#include "log.h"
#include "philata/auth.h"
#include "philata/config.h"
#include "philata/migrate.h"

static gint
run_create(const PhilataConfig *config,
           const gchar *username,
           const gchar *password,
           GError **error)
{
  if (!philata_auth_create_admin(config, username, password, error)) {
    return 1;
  }

  philata_log_info("created admin: %s", username);
  return 0;
}

static gint
run_list(const PhilataConfig *config,
         GError **error)
{
  GPtrArray *usernames = philata_auth_list_admin_usernames(config, error);

  if (usernames == NULL) {
    return 1;
  }

  for (guint i = 0; i < usernames->len; i++) {
    philata_log_info("%s\n", (const gchar *) g_ptr_array_index(usernames, i));
  }

  g_ptr_array_unref(usernames);
  return 0;
}

static gint
run_delete(const PhilataConfig *config,
           const gchar *username,
           GError **error)
{
  gboolean deleted = FALSE;

  if (!philata_auth_delete_admin(config, username, &deleted, error)) {
    return 1;
  }

  philata_log_info("%s admin: %s\n", deleted ? "deleted" : "not found", username);
  return 0;
}

static gint
run_set_password(const PhilataConfig *config,
                 const gchar *username,
                 const gchar *password,
                 GError **error)
{
  gboolean updated = FALSE;

  if (!philata_auth_set_admin_password(config, username, password, &updated, error)) {
    return 1;
  }

  philata_log_info("%s password for admin: %s\n", updated ? "updated" : "not found", username);
  return 0;
}

static gchar *
default_config_path(void)
{
  return philata_config_default_path();
}

int
main(int argc, char **argv)
{
  gchar *config_path = default_config_path();
  PhilataConfig *config = NULL;
  GError *error = NULL;
  GOptionContext *options = NULL;
  GOptionEntry entries[] = {
    { "config", 'c', 0, G_OPTION_ARG_FILENAME, &config_path, "Path to config file", "FILE" },
    { NULL }
  };
  gint exit_code = 0;

  options = g_option_context_new("[create|list|delete|set-password]");
  g_option_context_add_main_entries(options, entries, NULL);

  if (!g_option_context_parse(options, &argc, &argv, &error)) {
    philata_log_error("%s\n", error->message);
    g_clear_error(&error);
    g_option_context_free(options);
    g_free(config_path);
    return 1;
  }

  if (argc < 2) {
    philata_log_error("usage: philata-admin [--config FILE] <command> [args]\n");
    g_option_context_free(options);
    g_free(config_path);
    return 1;
  }

  if (!philata_config_load_file(config_path, &config, &error)) {
    philata_log_error("%s\n", error->message);
    g_clear_error(&error);
    g_option_context_free(options);
    g_free(config_path);
    return 1;
  }

  if (!philata_migrate_apply_pending(config, NULL, &error)) {
    philata_log_error("%s\n", error->message);
    g_clear_error(&error);
    philata_config_free(config);
    g_option_context_free(options);
    g_free(config_path);
    return 1;
  }

  if (g_strcmp0(argv[1], "create") == 0) {
    if (argc != 4) {
      philata_log_error("usage: philata-admin create <username> <password>\n");
      exit_code = 1;
    } else {
      exit_code = run_create(config, argv[2], argv[3], &error);
    }
  } else if (g_strcmp0(argv[1], "list") == 0) {
    if (argc != 2) {
      philata_log_error("usage: philata-admin list\n");
      exit_code = 1;
    } else {
      exit_code = run_list(config, &error);
    }
  } else if (g_strcmp0(argv[1], "delete") == 0) {
    if (argc != 3) {
      philata_log_error("usage: philata-admin delete <username>\n");
      exit_code = 1;
    } else {
      exit_code = run_delete(config, argv[2], &error);
    }
  } else if (g_strcmp0(argv[1], "set-password") == 0) {
    if (argc != 4) {
      philata_log_error("usage: philata-admin set-password <username> <password>\n");
      exit_code = 1;
    } else {
      exit_code = run_set_password(config, argv[2], argv[3], &error);
    }
  } else {
    philata_log_error("unknown command: %s\n", argv[1]);
    exit_code = 1;
  }

  if (error != NULL) {
    philata_log_error("%s\n", error->message);
    g_clear_error(&error);
  }

  philata_config_free(config);
  g_option_context_free(options);
  g_free(config_path);
  return exit_code;
}
