#include <glib.h>
#include <glib/gstdio.h>

#include "log.h"
#include "philatelist/config.h"
#include "philatelist/migrate.h"

static gint
run_list_command(const PhilatelistConfig *config,
                 gboolean dry_run,
                 GError **error)
{
  PhilatelistMigrationPlan *plan = philatelist_migrate_discover(config->migration_dir,
                                                                config->db_backend,
                                                                error);

  if (plan == NULL) {
    return 1;
  }

  for (guint i = 0; i < philatelist_migration_plan_length(plan); i++) {
    const PhilatelistMigration *migration = philatelist_migration_plan_get(plan, i);

    philatelist_log_info("%03u %s %s%s",
            migration->version,
            migration->name,
            migration->path,
            dry_run ? " [pending-check-required]" : "");
  }

  philatelist_migration_plan_free(plan);
  return 0;
}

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

int
main(int argc, char **argv)
{
  gchar *config_path = default_config_path();
  gboolean dry_run = FALSE;
  PhilatelistConfig *config = NULL;
  GError *error = NULL;
  GOptionContext *options = NULL;
  GOptionEntry entries[] = {
    { "config", 'c', 0, G_OPTION_ARG_FILENAME, &config_path, "Path to config file", "FILE" },
    { "dry-run", 0, 0, G_OPTION_ARG_NONE, &dry_run, "List pending migrations without applying", NULL },
    { NULL }
  };
  gint exit_code = 0;

  options = g_option_context_new("[up|list]");
  g_option_context_add_main_entries(options, entries, NULL);

  if (!g_option_context_parse(options, &argc, &argv, &error)) {
    philatelist_log_error("%s\n", error->message);
    g_clear_error(&error);
    g_option_context_free(options);
    g_free(config_path);
    return 1;
  }

  if (!philatelist_config_load_file(config_path, &config, &error)) {
    philatelist_log_error("%s\n", error->message);
    g_clear_error(&error);
    g_option_context_free(options);
    g_free(config_path);
    return 1;
  }

  if (argc > 1 && g_strcmp0(argv[1], "list") == 0) {
    exit_code = run_list_command(config, dry_run, &error);
  } else if (dry_run) {
    exit_code = run_list_command(config, TRUE, &error);
  } else if (argc == 1 || g_strcmp0(argv[1], "up") == 0) {
    guint applied_count = 0;

    if (!philatelist_migrate_apply_pending(config, &applied_count, &error)) {
      exit_code = 1;
    } else {
      philatelist_log_info("Applied %u pending migration(s)\n", applied_count);
    }
  } else {
    philatelist_log_error("Unknown command: %s\n", argv[1]);
    exit_code = 1;
  }

  if (error != NULL) {
    philatelist_log_error("%s\n", error->message);
    g_clear_error(&error);
  }

  philatelist_config_free(config);
  g_option_context_free(options);
  g_free(config_path);
  return exit_code;
}
