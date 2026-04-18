#include <unistd.h>

#include <glib.h>
#include <glib/gstdio.h>

#include "philatelist/config.h"

static gchar *
write_temp_config(const gchar *contents)
{
  gchar *path = NULL;
  gint fd = g_file_open_tmp("philatelist-config-XXXXXX.conf", &path, NULL);

  g_assert_cmpint(fd, >=, 0);
  g_assert_cmpint(close(fd), ==, 0);
  g_assert_true(g_file_set_contents(path, contents, -1, NULL));

  return path;
}

static void
test_loads_valid_sqlite_config(void)
{
  const gchar *contents =
    "server: {\n"
    "  http_listen = \"127.0.0.1\";\n"
    "  http_port = 8080;\n"
    "  gemini_listen = \"127.0.0.1\";\n"
    "  gemini_port = 1965;\n"
    "  tls_cert_file = \"/tmp/cert.pem\";\n"
    "  tls_key_file = \"/tmp/key.pem\";\n"
    "};\n"
    "database: {\n"
    "  backend = \"sqlite\";\n"
    "  sqlite_path = \"./var/philatelist.db\";\n"
    "};\n"
    "paths: {\n"
    "  migration_dir = \"./migrations\";\n"
    "  storage_root_dir = \"./var/storage\";\n"
    "};\n"
    "templates: {\n"
    "  user_override_dir = \"/var/lib/philatelist/user-templates\";\n"
    "  system_dirs = (\"/etc/philatelist/templates\", \"/var/lib/philatelist/site/templates\");\n"
    "  prefer_embedded = false;\n"
    "  compiled_cache_enabled = true;\n"
    "  render_cache_enabled = true;\n"
    "  render_cache_entries = 128;\n"
    "  render_cache_ttl_sec = 45;\n"
    "};\n";
  gchar *path = write_temp_config(contents);
  PhilatelistConfig *config = NULL;
  GError *error = NULL;

  g_assert_true(philatelist_config_load_file(path, &config, &error));
  g_assert_no_error(error);
  g_assert_nonnull(config);
  g_assert_cmpstr(config->http_listen, ==, "127.0.0.1");
  g_assert_cmpuint(config->http_port, ==, 8080);
  g_assert_cmpint(config->db_backend, ==, PHILATELIST_DB_BACKEND_SQLITE);
  g_assert_cmpstr(config->sqlite_path, ==, "./var/philatelist.db");
  g_assert_cmpstr(config->migration_dir, ==, "./migrations");
  g_assert_cmpstr(config->storage_root_dir, ==, "./var/storage");
  g_assert_cmpstr(config->template_user_override_dir, ==, "/var/lib/philatelist/user-templates");
  g_assert_nonnull(config->template_system_dirs);
  g_assert_cmpuint(config->template_system_dirs->len, ==, 2);
  g_assert_cmpstr(g_ptr_array_index(config->template_system_dirs, 0), ==, "/etc/philatelist/templates");
  g_assert_cmpstr(g_ptr_array_index(config->template_system_dirs, 1), ==, "/var/lib/philatelist/site/templates");
  g_assert_cmpuint(config->template_render_cache_entries, ==, 128);
  g_assert_cmpuint(config->template_render_cache_ttl_sec, ==, 45);

  philatelist_config_free(config);
  g_assert_cmpint(g_unlink(path), ==, 0);
  g_free(path);
}

static void
test_loads_valid_mariadb_config(void)
{
  const gchar *contents =
    "server: {\n"
    "  http_listen = \"0.0.0.0\";\n"
    "  http_port = 8080;\n"
    "  gemini_listen = \"0.0.0.0\";\n"
    "  gemini_port = 1965;\n"
    "  tls_cert_file = \"/tmp/cert.pem\";\n"
    "  tls_key_file = \"/tmp/key.pem\";\n"
    "};\n"
    "database: {\n"
    "  backend = \"mariadb\";\n"
    "  host = \"127.0.0.1\";\n"
    "  port = 3306;\n"
    "  database = \"philatelist\";\n"
    "  user = \"philatelist\";\n"
    "  password = \"secret\";\n"
    "};\n"
    "paths: {\n"
    "  migration_dir = \"./migrations\";\n"
    "  storage_root_dir = \"./var/storage\";\n"
    "};\n";
  gchar *path = write_temp_config(contents);
  PhilatelistConfig *config = NULL;
  GError *error = NULL;

  g_assert_true(philatelist_config_load_file(path, &config, &error));
  g_assert_no_error(error);
  g_assert_nonnull(config);
  g_assert_cmpint(config->db_backend, ==, PHILATELIST_DB_BACKEND_MARIADB);
  g_assert_cmpstr(config->mariadb_host, ==, "127.0.0.1");
  g_assert_cmpuint(config->mariadb_port, ==, 3306);
  g_assert_cmpstr(config->mariadb_database, ==, "philatelist");
  g_assert_cmpstr(config->mariadb_user, ==, "philatelist");

  philatelist_config_free(config);
  g_assert_cmpint(g_unlink(path), ==, 0);
  g_free(path);
}

static void
test_rejects_missing_required_keys(void)
{
  const gchar *contents =
    "server: {\n"
    "  http_listen = \"127.0.0.1\";\n"
    "  http_port = 8080;\n"
    "};\n"
    "database: {\n"
    "  backend = \"sqlite\";\n"
    "};\n";
  gchar *path = write_temp_config(contents);
  PhilatelistConfig *config = NULL;
  GError *error = NULL;

  g_assert_false(philatelist_config_load_file(path, &config, &error));
  g_assert_error(error, PHILATELIST_CONFIG_ERROR, PHILATELIST_CONFIG_ERROR_MISSING_KEY);
  g_assert_null(config);

  g_clear_error(&error);
  g_assert_cmpint(g_unlink(path), ==, 0);
  g_free(path);
}

static void
test_applies_template_defaults_when_section_missing(void)
{
  const gchar *contents =
    "server: {\n"
    "  http_listen = \"127.0.0.1\";\n"
    "  http_port = 8080;\n"
    "  gemini_listen = \"127.0.0.1\";\n"
    "  gemini_port = 1965;\n"
    "  tls_cert_file = \"/tmp/cert.pem\";\n"
    "  tls_key_file = \"/tmp/key.pem\";\n"
    "};\n"
    "database: {\n"
    "  backend = \"sqlite\";\n"
    "  sqlite_path = \"./var/philatelist.db\";\n"
    "};\n"
    "paths: {\n"
    "  migration_dir = \"./migrations\";\n"
    "  storage_root_dir = \"./var/storage\";\n"
    "};\n";
  gchar *path = write_temp_config(contents);
  PhilatelistConfig *config = NULL;
  GError *error = NULL;

  g_assert_true(philatelist_config_load_file(path, &config, &error));
  g_assert_no_error(error);
  g_assert_nonnull(config);
  g_assert_null(config->template_user_override_dir);
  g_assert_nonnull(config->template_system_dirs);
  g_assert_cmpuint(config->template_system_dirs->len, ==, 0);
  g_assert_false(config->template_prefer_embedded);
  g_assert_true(config->template_compiled_cache_enabled);
  g_assert_true(config->template_render_cache_enabled);
  g_assert_cmpuint(config->template_render_cache_entries, ==, 256);
  g_assert_cmpuint(config->template_render_cache_ttl_sec, ==, 60);

  philatelist_config_free(config);
  g_assert_cmpint(g_unlink(path), ==, 0);
  g_free(path);
}

int
main(int argc, char **argv)
{
  g_test_init(&argc, &argv, NULL);

  g_test_add_func("/config/load/sqlite", test_loads_valid_sqlite_config);
  g_test_add_func("/config/load/mariadb", test_loads_valid_mariadb_config);
  g_test_add_func("/config/load/rejects-missing-required-keys", test_rejects_missing_required_keys);
  g_test_add_func("/config/load/applies-template-defaults-when-section-missing",
                  test_applies_template_defaults_when_section_missing);

  return g_test_run();
}
