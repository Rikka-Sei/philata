#ifndef PHILATELIST_TEST_MARIADB_ENV_H
#define PHILATELIST_TEST_MARIADB_ENV_H

#include <glib.h>

#include "philatelist/config.h"

static gboolean
mariadb_test_env_available(void)
{
  return g_getenv("PHILATELIST_TEST_MARIADB_HOST") != NULL &&
         g_getenv("PHILATELIST_TEST_MARIADB_PORT") != NULL &&
         g_getenv("PHILATELIST_TEST_MARIADB_DATABASE") != NULL &&
         g_getenv("PHILATELIST_TEST_MARIADB_USER") != NULL &&
         g_getenv("PHILATELIST_TEST_MARIADB_PASSWORD") != NULL;
}

static gchar *
test_project_migrations_dir(void)
{
  gchar *cwd = g_get_current_dir();
  gchar *dir = g_canonicalize_filename("../migrations", cwd);

  g_free(cwd);
  return dir;
}

static void
init_live_mariadb_config_from_env(PhilatelistConfig *config)
{
  const gchar *port_value = NULL;
  gchar *storage_root = NULL;

  memset(config, 0, sizeof(*config));
  config->db_backend = PHILATELIST_DB_BACKEND_MARIADB;
  config->mariadb_host = g_strdup(g_getenv("PHILATELIST_TEST_MARIADB_HOST"));
  port_value = g_getenv("PHILATELIST_TEST_MARIADB_PORT");
  config->mariadb_port = port_value != NULL ? (guint) g_ascii_strtoull(port_value, NULL, 10) : 0;
  config->mariadb_database = g_strdup(g_getenv("PHILATELIST_TEST_MARIADB_DATABASE"));
  config->mariadb_user = g_strdup(g_getenv("PHILATELIST_TEST_MARIADB_USER"));
  config->mariadb_password = g_strdup(g_getenv("PHILATELIST_TEST_MARIADB_PASSWORD"));
  config->migration_dir = test_project_migrations_dir();
  storage_root = g_build_filename(g_get_tmp_dir(),
                                  "philatelist-mariadb-test-storage",
                                  config->mariadb_database != NULL ? config->mariadb_database : "default",
                                  NULL);
  config->storage_root_dir = storage_root;
  config->template_system_dirs = g_ptr_array_new_with_free_func(g_free);
}

static void
clear_inline_config(PhilatelistConfig *config)
{
  g_free(config->sqlite_path);
  g_free(config->mariadb_host);
  g_free(config->mariadb_database);
  g_free(config->mariadb_user);
  g_free(config->mariadb_password);
  g_free(config->migration_dir);
  g_free(config->storage_root_dir);
  if (config->template_system_dirs != NULL) {
    g_ptr_array_unref(config->template_system_dirs);
  }
}

#endif
