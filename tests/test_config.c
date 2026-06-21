#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include <glib.h>
#include <glib/gstdio.h>

#include "philatelist/config.h"
#include "philatelist/gemini_server.h"
#include "philatelist/http_server.h"

static const gchar kTestSelfSignedGeminiCertPem[] =
"-----BEGIN CERTIFICATE-----\n"
"MIICpDCCAYwCCQDEPnZL8RazaDANBgkqhkiG9w0BAQsFADAUMRIwEAYDVQQDDAls\n"
"b2NhbGhvc3QwHhcNMjYwNjAyMDkzNDU4WhcNMjYwNjAzMDkzNDU4WjAUMRIwEAYD\n"
"VQQDDAlsb2NhbGhvc3QwggEiMA0GCSqGSIb3DQEBAQUAA4IBDwAwggEKAoIBAQC7\n"
"csVDkEeqntU6gjmQR7QUCQbvVIEpFzpFf8lilG1eq6fLhuEtHwtqVfUyUAcl18ak\n"
"behsIgVctqn6PTByBu19YHwMoGdZNfthL4iT2EEl47iAEb/EUmkIPftie1jv92LS\n"
"m5nuJSVnImF/blMeJIaGKpLcQm4dagDTv8RWbCYfwgIKbEZ5JVMi9X3boiofJrmu\n"
"oLlPq8UIMCCEsI3u9MJi+rluSRHULdHQ6jmFKAw1h4In3RI0IvOyEYu+LHjqtZmp\n"
"X8Nzgt9GE1qUTc9ZlnoTHvsqA003hzYzMQMj6pXHis4EnIXk+gNLL5mGCJERcD5U\n"
"IJthvn5Ju492gOJ8D+VLAgMBAAEwDQYJKoZIhvcNAQELBQADggEBALH7Yx/T2Cq3\n"
"d7QEqCRUeelnYC6aEh15Wo5DhZibHGaYsvZHxieKDsMkZpDX9imdlvL/e4HTo7Nc\n"
"jSHKMS7uiYCjdlXpp7RmccHJvTDiMW6tp8kkZtfcHKvoUZJxntp0E20gyl8Ihuae\n"
"i+n3/lgz2yefpoOPcRtkxAjYcvS7N0gVIUmzTUcMBRrQcSkjbwsGNTA7E4WfCXHS\n"
"HMm3CuID25iF6Co823zNuJAbFqqTezKruHlhZxK5XQKygSfMKC31XC5xZo8Dx8Bp\n"
"GpXLc05kIOtWLf7X/oBsar+zh0rH7AszbW4wAtO4/XLruLwwOSNiLGY7HxNTv+ht\n"
"M4SpV45ifGs=\n"
"-----END CERTIFICATE-----\n";

static const gchar kTestSelfSignedGeminiKeyPem[] =
"-----BEGIN PRIVATE KEY-----\n"
"MIIEvQIBADANBgkqhkiG9w0BAQEFAASCBKcwggSjAgEAAoIBAQC7csVDkEeqntU6\n"
"gjmQR7QUCQbvVIEpFzpFf8lilG1eq6fLhuEtHwtqVfUyUAcl18akbehsIgVctqn6\n"
"PTByBu19YHwMoGdZNfthL4iT2EEl47iAEb/EUmkIPftie1jv92LSm5nuJSVnImF/\n"
"blMeJIaGKpLcQm4dagDTv8RWbCYfwgIKbEZ5JVMi9X3boiofJrmuoLlPq8UIMCCE\n"
"sI3u9MJi+rluSRHULdHQ6jmFKAw1h4In3RI0IvOyEYu+LHjqtZmpX8Nzgt9GE1qU\n"
"Tc9ZlnoTHvsqA003hzYzMQMj6pXHis4EnIXk+gNLL5mGCJERcD5UIJthvn5Ju492\n"
"gOJ8D+VLAgMBAAECggEBAIDugozkcscDFTt3U0zQZSbaxrBb+bNfzK79JHHwEgJq\n"
"I7I0hjHZBqsPkOYYcbIv5uw2xQWLqRCKfAQpjmcAKN5yPSEaO7v7C3tfjJvUxYrg\n"
"RYmhq7vHy4Llz0GAAj6cdJbUfF53onB8D3/tTLKRAQ7LvdROxRrqTMNZRh0Dqn1w\n"
"br5wSiWXsQho5cZzH2NVAhYI/o6O2g1zGzcAaAWlsngSACFT8scqraUVlSnorFwx\n"
"kogRzDbKKCj/VbfcQxI/qlzPqfoy+yjw1Rhfb9q2ew2hMMd2ctbbumCS+X7XS+XC\n"
"m8Awj4sBqfGody784xHj9GknKSJdAy7q5AuQtKnyxgECgYEA+WdNqe30BC28DSeh\n"
"nbtHWvkd2bpyo2jaamfxb4DVT+xYgI9+WhMRm8fjjH1kmjtEr4VWokV+H7H+9Frv\n"
"I4h35nzka5oISANicNtbjdnIX5tGhMfOH3jJ0zbPJX4rqmvshCdx9C9vx6NwcUEf\n"
"6GdigNP5Lis7jz0t0s7Jcs/n8csCgYEAwGf43YBVz03C1og5FBr5XE550U7uahLu\n"
"TbVGyRLlcNFcBENvekcsPnyttOG0E4HmVGoYpfh9PWKs0Z0hwxyCb4LKspn4aHcz\n"
"Fn072uDHUAVayGh1hUNah7pCWMJC7iVehABf5Z0izQUbnmV7wdRSmkXa+ULJ6b7F\n"
"5bB4KLQTaoECgYBYgWFdMVVL+lLmtC61Q9WRoiAGuRSfisEfy50xPZ31S+EoVkO3\n"
"gVbZWnkUzRbbaLb6Nq5EzbZxVwAsBO0iRfaOs7l3ueTAcXsIo798ulFSJE9FJYav\n"
"QnUU4Dloi7rBMqVvTHQy/HaFeSmY90x0c+PP5eliifML5OETE1EHzmH4OwKBgGjJ\n"
"95tDYvi1hDDtHhEaI8cnImdhkq2Iw+rkmLm4JefMzk2wII27J5ictMp3xmh9beF5\n"
"qxTxgdwl2rOK3bFy3IM4+4ZMHyNeEB/mcuvhUgv97pSJd7/tj+euBKZsnqEvDwvb\n"
"XF8ktqhsaL9azA0jwx0sgHcS7f71HLjc5IReltiBAoGAfvF8Kxq1UBQ1H8b7Hm+G\n"
"/CtcRKs9NMxPCehOWmR+IOHZkuRReTpA9ye5iVVL4nUuGHbCF07yQJOWf56PJGQg\n"
"s3nDLnDuR8EgWLAeeDCpRHLc4t6Yp0DLlAOZ4Ugok1PVfxY2jF1VG5i/Y59i157W\n"
"BXSg97eva6PDbmQNdMj9ZIE=\n"
"-----END PRIVATE KEY-----\n";

static guint
find_ephemeral_port(void)
{
  gint sock = -1;
  struct sockaddr_in address = { 0 };
  socklen_t address_len = sizeof(address);
  guint port = 0;

  sock = socket(AF_INET, SOCK_STREAM, 0);
  if (sock < 0) {
    return 0;
  }

  address.sin_family = AF_INET;
  address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  address.sin_port = 0;

  if (bind(sock, (struct sockaddr *) &address, sizeof(address)) == 0 &&
      getsockname(sock, (struct sockaddr *) &address, &address_len) == 0) {
    port = ntohs(address.sin_port);
  }

  close(sock);
  return port;
}

static gboolean
is_tcp_port_available(guint port)
{
  gint sock = -1;
  struct sockaddr_in address = { 0 };
  gboolean available = FALSE;

  sock = socket(AF_INET, SOCK_STREAM, 0);
  if (sock < 0) {
    return FALSE;
  }

  address.sin_family = AF_INET;
  address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  address.sin_port = htons((guint16) port);

  if (bind(sock, (struct sockaddr *) &address, sizeof(address)) == 0) {
    available = TRUE;
  }

  close(sock);
  return available;
}

static guint
find_available_port(void)
{
  guint port = 0;

  port = find_ephemeral_port();
  while (port != 0 && !is_tcp_port_available(port)) {
    port = find_ephemeral_port();
  }

  if (port != 0) {
    return port;
  }

  for (port = 18080; port < 18120; port += 1) {
    if (is_tcp_port_available(port)) {
      return port;
    }
  }

  return 0;
}

static gboolean
pick_next_available_port(guint *port)
{
  guint candidate = *port;

  if (candidate == 0) {
    candidate = 18080;
  } else {
    candidate = (candidate >= 65535) ? 1025 : candidate + 1;
  }

  for (guint attempts = 0; attempts < 60000; attempts++) {
    if (is_tcp_port_available(candidate)) {
      *port = candidate;
      return TRUE;
    }

    candidate++;
    if (candidate > 65535) {
      candidate = 1025;
    }
  }

  return FALSE;
}

static PhilatelistHttpServer *
start_http_server_with_retry(PhilatelistConfig *config,
                             GError **error,
                             guint attempts)
{
  PhilatelistHttpServer *server = NULL;

  for (guint i = 0; i < attempts; i++) {
    server = philatelist_http_server_start(config, error);
    if (server != NULL) {
      return server;
    }

    if (error != NULL && *error != NULL &&
        g_str_has_prefix((*error)->message, "Operation not permitted")) {
      return NULL;
    }

    g_clear_error(error);
    if (!pick_next_available_port(&config->http_port)) {
      g_set_error(error,
                  PHILATELIST_CONFIG_ERROR,
                  PHILATELIST_CONFIG_ERROR_INVALID_VALUE,
                  "no available TCP port found for HTTP server");
      return NULL;
    }
  }

  return NULL;
}

static PhilatelistGeminiServer *
start_gemini_server_with_retry(PhilatelistConfig *config,
                               GError **error,
                               guint attempts)
{
  PhilatelistGeminiServer *server = NULL;

  for (guint i = 0; i < attempts; i++) {
    server = philatelist_gemini_server_start(config, error);
    if (server != NULL) {
      return server;
    }

    if (error != NULL && *error != NULL &&
        (g_str_has_prefix((*error)->message, "Operation not permitted") ||
         g_str_has_prefix((*error)->message, "TLS support is not available"))) {
      return NULL;
    }

    g_clear_error(error);
    if (!pick_next_available_port(&config->gemini_port)) {
      g_set_error(error,
                  PHILATELIST_CONFIG_ERROR,
                  PHILATELIST_CONFIG_ERROR_INVALID_VALUE,
                  "no available TCP port found for Gemini server");
      return NULL;
    }
  }

  return NULL;
}

static gchar *
project_migrations_dir(void)
{
  gchar *cwd = g_get_current_dir();
  gchar *dir = g_canonicalize_filename("../migrations", cwd);
  g_free(cwd);
  return dir;
}

static gchar *
build_app_config_contents(const gchar *db_path,
                         const gchar *migration_dir,
                         const gchar *storage_root_dir,
                         guint http_port,
                         gboolean use_gemini,
                         guint gemini_port,
                         const gchar *gemini_cert_file,
                         const gchar *gemini_key_file)
{
  if (use_gemini) {
    return g_strdup_printf("server: {\n"
                           "  http_listen = \"127.0.0.1\";\n"
                           "  http_port = %u;\n"
                           "  gemini_listen = \"127.0.0.1\";\n"
                           "  gemini_port = %u;\n"
                           "  tls_cert_file = \"%s\";\n"
                           "  tls_key_file = \"%s\";\n"
                           "};\n"
                           "database: {\n"
                           "  backend = \"sqlite\";\n"
                           "  sqlite_path = \"%s\";\n"
                           "};\n"
                           "paths: {\n"
                           "  migration_dir = \"%s\";\n"
                           "  storage_root_dir = \"%s\";\n"
                           "};\n",
                           http_port,
                           gemini_port,
                           gemini_cert_file,
                           gemini_key_file,
                           db_path,
                           migration_dir,
                           storage_root_dir);
  }

  return g_strdup_printf("server: {\n"
                         "  http_listen = \"127.0.0.1\";\n"
                         "  http_port = %u;\n"
                         "};\n"
                         "database: {\n"
                         "  backend = \"sqlite\";\n"
                         "  sqlite_path = \"%s\";\n"
                         "};\n"
                         "paths: {\n"
                         "  migration_dir = \"%s\";\n"
                         "  storage_root_dir = \"%s\";\n"
                         "};\n",
                         http_port,
                         db_path,
                         migration_dir,
                         storage_root_dir);
}

static gboolean
choose_distinct_ports(guint *http_port,
                     guint *gemini_port)
{
  *http_port = find_available_port();
  *gemini_port = find_available_port();

  if (*http_port == 0) {
    *http_port = 18080;
  }
  if (*gemini_port == 0) {
    *gemini_port = 18081;
  }

  while (*gemini_port == *http_port) {
    *gemini_port += 1;
  }

  return TRUE;
}

static void
cleanup_path_if_exists(const gchar *path)
{
  if (path != NULL && g_file_test(path, G_FILE_TEST_EXISTS)) {
    g_assert_cmpint(g_remove(path), ==, 0);
  }
}

static void
cleanup_directory_if_empty(const gchar *path)
{
  if (path != NULL && g_file_test(path, G_FILE_TEST_IS_DIR)) {
    g_assert_cmpint(g_rmdir(path), ==, 0);
  }
}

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

static void
test_loads_without_gemini_section(void)
{
  const gchar *contents =
    "server: {\n"
    "  http_listen = \"127.0.0.1\";\n"
    "  http_port = 8080;\n"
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
  g_assert_cmpstr(config->http_listen, ==, "127.0.0.1");
  g_assert_cmpuint(config->http_port, ==, 8080);
  g_assert_false(config->gemini_enabled);
  g_assert_null(config->gemini_listen);
  g_assert_cmpuint(config->gemini_port, ==, 0);
  g_assert_null(config->tls_cert_file);
  g_assert_null(config->tls_key_file);

  philatelist_config_free(config);
  g_assert_cmpint(g_unlink(path), ==, 0);
  g_free(path);
}

static void
test_app_starts_without_gemini_config(void)
{
  gchar *work_dir = NULL;
  gchar *db_path = NULL;
  gchar *storage_root_dir = NULL;
  gchar *migration_dir = NULL;
  gchar *config_contents = NULL;
  gchar *config_path = NULL;
  PhilatelistConfig *config = NULL;
  PhilatelistHttpServer *http_server = NULL;
  GError *error = NULL;
  guint http_port = 0;
  guint gemini_port = 0;
  const gchar *skip_reason = NULL;

  work_dir = g_dir_make_tmp("philatelist-app-test-XXXXXX", NULL);
  g_assert_nonnull(work_dir);
  db_path = g_build_filename(work_dir, "app.db", NULL);
  storage_root_dir = g_build_filename(work_dir, "storage", NULL);
  migration_dir = project_migrations_dir();
  g_assert_true(g_mkdir_with_parents(storage_root_dir, 0700) == 0);

  g_assert_true(choose_distinct_ports(&http_port, &gemini_port));
  config_contents = build_app_config_contents(db_path,
                                             migration_dir,
                                             storage_root_dir,
                                             http_port,
                                             FALSE,
                                             0,
                                             NULL,
                                             NULL);
  config_path = write_temp_config(config_contents);
  g_free(config_contents);

  g_assert_true(philatelist_config_load_file(config_path, &config, &error));
  g_assert_no_error(error);
  g_assert_nonnull(config);
  g_assert_false(config->gemini_enabled);
  g_assert_cmpstr(config->http_listen, ==, "127.0.0.1");
  g_assert_cmpuint(config->http_port, ==, http_port);
  g_assert_null(config->gemini_listen);
  g_assert_cmpuint(config->gemini_port, ==, 0);
  g_assert_null(config->tls_cert_file);
  g_assert_null(config->tls_key_file);
  g_assert_cmpuint(gemini_port, !=, http_port);

  http_server = start_http_server_with_retry(config, &error, 8);
  if (http_server == NULL) {
    if (error != NULL && g_str_has_prefix(error->message, "Operation not permitted")) {
      skip_reason = "Cannot bind sockets in current environment";
      g_clear_error(&error);
    } else if (error != NULL &&
               g_str_has_prefix(error->message, "no available TCP port found for HTTP server")) {
      skip_reason = "No TCP port available in current environment";
      g_clear_error(&error);
    } else {
      g_assert_no_error(error);
    }
  }

  if (skip_reason != NULL) {
    if (http_server != NULL) {
      philatelist_http_server_stop(http_server);
      http_server = NULL;
    }
    philatelist_config_free(config);
    cleanup_path_if_exists(config_path);
    cleanup_path_if_exists(db_path);
    cleanup_directory_if_empty(storage_root_dir);
    cleanup_directory_if_empty(work_dir);
    g_free(config_path);
    g_free(db_path);
    g_free(storage_root_dir);
    g_free(work_dir);
    g_free(migration_dir);
    g_test_skip(skip_reason);
    return;
  }

  g_assert_nonnull(http_server);

  if (config->gemini_enabled) {
    g_assert_not_reached();
  }

  philatelist_http_server_stop(http_server);
  philatelist_config_free(config);

  cleanup_path_if_exists(config_path);
  cleanup_path_if_exists(db_path);
  cleanup_directory_if_empty(storage_root_dir);
  cleanup_directory_if_empty(work_dir);
  g_free(config_path);
  g_free(db_path);
  g_free(storage_root_dir);
  g_free(work_dir);
  g_free(migration_dir);
}

static void
test_app_starts_with_full_gemini_config(void)
{
  gchar *work_dir = NULL;
  gchar *db_path = NULL;
  gchar *storage_root_dir = NULL;
  gchar *migration_dir = NULL;
  gchar *config_contents = NULL;
  gchar *config_path = NULL;
  gchar *cert_path = NULL;
  gchar *key_path = NULL;
  PhilatelistConfig *config = NULL;
  PhilatelistHttpServer *http_server = NULL;
  PhilatelistGeminiServer *gemini_server = NULL;
  GError *error = NULL;
  guint http_port = 0;
  guint gemini_port = 0;
  const gchar *skip_reason = NULL;

  work_dir = g_dir_make_tmp("philatelist-app-test-XXXXXX", NULL);
  g_assert_nonnull(work_dir);
  db_path = g_build_filename(work_dir, "app-with-gemini.db", NULL);
  storage_root_dir = g_build_filename(work_dir, "storage", NULL);
  migration_dir = project_migrations_dir();
  g_assert_true(g_mkdir_with_parents(storage_root_dir, 0700) == 0);

  g_assert_true(choose_distinct_ports(&http_port, &gemini_port));
  cert_path = g_build_filename(work_dir, "philatelist-gemini-cert.pem", NULL);
  key_path = g_build_filename(work_dir, "philatelist-gemini-key.pem", NULL);
  g_assert_true(g_file_set_contents(cert_path, kTestSelfSignedGeminiCertPem, -1, NULL));
  g_assert_true(g_file_set_contents(key_path, kTestSelfSignedGeminiKeyPem, -1, NULL));

  config_contents = build_app_config_contents(db_path,
                                             migration_dir,
                                             storage_root_dir,
                                             http_port,
                                             TRUE,
                                             gemini_port,
                                             cert_path,
                                             key_path);
  config_path = write_temp_config(config_contents);
  g_free(config_contents);

  g_assert_true(philatelist_config_load_file(config_path, &config, &error));
  g_assert_no_error(error);
  g_assert_nonnull(config);
  g_assert_true(config->gemini_enabled);
  g_assert_cmpstr(config->gemini_listen, ==, "127.0.0.1");
  g_assert_cmpuint(config->gemini_port, ==, gemini_port);
  g_assert_cmpstr(config->tls_cert_file, ==, cert_path);
  g_assert_cmpstr(config->tls_key_file, ==, key_path);

  http_server = start_http_server_with_retry(config, &error, 8);
  if (http_server == NULL) {
    if (error != NULL && g_str_has_prefix(error->message, "Operation not permitted")) {
      skip_reason = "Cannot bind sockets in current environment";
      g_clear_error(&error);
    } else if (error != NULL &&
               g_str_has_prefix(error->message, "no available TCP port found for HTTP server")) {
      skip_reason = "No TCP port available in current environment";
      g_clear_error(&error);
    } else {
      g_assert_no_error(error);
    }
  }
  if (skip_reason != NULL) {
    if (http_server != NULL) {
      philatelist_http_server_stop(http_server);
      http_server = NULL;
    }
    if (config != NULL) {
      philatelist_config_free(config);
    }
    cleanup_path_if_exists(config_path);
    cleanup_path_if_exists(cert_path);
    cleanup_path_if_exists(key_path);
    cleanup_path_if_exists(db_path);
    cleanup_directory_if_empty(storage_root_dir);
    cleanup_directory_if_empty(work_dir);
    g_free(cert_path);
    g_free(key_path);
    g_free(config_path);
    g_free(db_path);
    g_free(storage_root_dir);
    g_free(work_dir);
    g_free(migration_dir);
    g_test_skip(skip_reason);
    return;
  }
  g_assert_nonnull(http_server);

  gemini_server = start_gemini_server_with_retry(config, &error, 8);
  if (gemini_server == NULL) {
    if (error != NULL && g_str_has_prefix(error->message, "Operation not permitted")) {
      skip_reason = "Cannot bind sockets in current environment";
      g_clear_error(&error);
    } else if (error != NULL &&
               g_str_has_prefix(error->message, "no available TCP port found for Gemini server")) {
      skip_reason = "No TCP port available in current environment";
      g_clear_error(&error);
    } else if (error != NULL &&
               g_str_has_prefix(error->message, "TLS support is not available")) {
      skip_reason = "TLS backend unavailable in current environment";
      g_clear_error(&error);
    } else {
      g_assert_no_error(error);
    }
  }
  if (skip_reason != NULL) {
    if (gemini_server != NULL) {
      philatelist_gemini_server_stop(gemini_server);
      gemini_server = NULL;
    }
    if (http_server != NULL) {
      philatelist_http_server_stop(http_server);
      http_server = NULL;
    }
    if (config != NULL) {
      philatelist_config_free(config);
    }
    cleanup_path_if_exists(config_path);
    cleanup_path_if_exists(cert_path);
    cleanup_path_if_exists(key_path);
    cleanup_path_if_exists(db_path);
    cleanup_directory_if_empty(storage_root_dir);
    cleanup_directory_if_empty(work_dir);
    g_free(cert_path);
    g_free(key_path);
    g_free(config_path);
    g_free(db_path);
    g_free(storage_root_dir);
    g_free(work_dir);
    g_free(migration_dir);
    g_test_skip(skip_reason);
    return;
  }
  g_assert_nonnull(gemini_server);

  g_assert_cmpuint(config->http_port, ==, http_port);
  g_assert_true(config->gemini_enabled);
  g_assert_cmpuint(config->gemini_port, ==, gemini_port);
  g_assert_cmpstr(config->tls_cert_file, ==, cert_path);
  g_assert_cmpstr(config->tls_key_file, ==, key_path);

  philatelist_gemini_server_stop(gemini_server);
  philatelist_http_server_stop(http_server);
  philatelist_config_free(config);

  cleanup_path_if_exists(config_path);
  cleanup_path_if_exists(cert_path);
  cleanup_path_if_exists(key_path);
  cleanup_path_if_exists(db_path);
  cleanup_directory_if_empty(storage_root_dir);
  cleanup_directory_if_empty(work_dir);
  g_free(cert_path);
  g_free(key_path);
  g_free(config_path);
  g_free(db_path);
  g_free(storage_root_dir);
  g_free(work_dir);
  g_free(migration_dir);
}

static void
test_loads_limits_overrides(void)
{
  const gchar *contents =
    "server: {\n"
    "  http_listen = \"127.0.0.1\";\n"
    "  http_port = 8080;\n"
    "};\n"
    "database: {\n"
    "  backend = \"sqlite\";\n"
    "  sqlite_path = \"./var/philatelist.db\";\n"
    "};\n"
    "paths: {\n"
    "  migration_dir = \"./migrations\";\n"
    "  storage_root_dir = \"./var/storage\";\n"
    "};\n"
    "limits: {\n"
    "  request_body_bytes = 123;\n"
    "  upload_file_bytes = 456;\n"
    "  form_field_bytes = 78;\n"
    "  multipart_file_count = 9;\n"
    "  comment_rate_capacity = 3;\n"
    "  comment_rate_window_sec = 30;\n"
    "  login_rate_capacity = 0;\n"
    "  login_rate_window_sec = 15;\n"
    "  share_rate_capacity = 0;\n"
    "  share_rate_window_sec = 20;\n"
    "  search_page_size = 12;\n"
    "};\n";
  gchar *path = NULL;
  PhilatelistConfig *config = NULL;
  GError *error = NULL;

  path = write_temp_config(contents);
  g_assert_true(philatelist_config_load_file(path, &config, &error));
  g_assert_no_error(error);
  g_assert_nonnull(config);
  g_assert_cmpuint(config->limits.request_body_bytes, ==, 123);
  g_assert_cmpuint(config->limits.upload_file_bytes, ==, 456);
  g_assert_cmpuint(config->limits.form_field_bytes, ==, 78);
  g_assert_cmpuint(config->limits.multipart_file_count, ==, 9);
  g_assert_cmpuint(config->limits.comment_rate_capacity, ==, 3);
  g_assert_cmpuint(config->limits.comment_rate_window_sec, ==, 30);
  g_assert_cmpuint(config->limits.login_rate_capacity, ==, 0);
  g_assert_cmpuint(config->limits.login_rate_window_sec, ==, 15);
  g_assert_cmpuint(config->limits.share_rate_capacity, ==, 0);
  g_assert_cmpuint(config->limits.share_rate_window_sec, ==, 20);
  g_assert_cmpuint(config->limits.search_page_size, ==, 12);

  philatelist_config_free(config);
  g_assert_cmpint(g_unlink(path), ==, 0);
  g_free(path);
}

static void
test_rejects_invalid_limits_values(void)
{
  const gchar *contents =
    "server: {\n"
    "  http_listen = \"127.0.0.1\";\n"
    "  http_port = 8080;\n"
    "};\n"
    "database: {\n"
    "  backend = \"sqlite\";\n"
    "  sqlite_path = \"./var/philatelist.db\";\n"
    "};\n"
    "paths: {\n"
    "  migration_dir = \"./migrations\";\n"
    "  storage_root_dir = \"./var/storage\";\n"
    "};\n"
    "limits: {\n"
    "  request_body_bytes = 0;\n"
    "};\n";
  gchar *path = write_temp_config(contents);
  PhilatelistConfig *config = NULL;
  GError *error = NULL;

  g_assert_false(philatelist_config_load_file(path, &config, &error));
  g_assert_error(error, PHILATELIST_CONFIG_ERROR, PHILATELIST_CONFIG_ERROR_INVALID_VALUE);
  g_assert_null(config);

  g_clear_error(&error);
  g_assert_cmpint(g_unlink(path), ==, 0);
  g_free(path);
}

static void
test_rejects_partial_gemini_configuration(void)
{
  const gchar *contents =
    "server: {\n"
    "  http_listen = \"127.0.0.1\";\n"
    "  http_port = 8080;\n"
    "  gemini_listen = \"127.0.0.1\";\n"
    "  gemini_port = 1965;\n"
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

  g_assert_false(philatelist_config_load_file(path, &config, &error));
  g_assert_error(error, PHILATELIST_CONFIG_ERROR, PHILATELIST_CONFIG_ERROR_MISSING_KEY);
  g_assert_null(config);
  g_assert_nonnull(error);
  g_assert_cmpstr(error->message, ==, "missing required config key: server.tls_cert_file");

  g_clear_error(&error);
  g_assert_cmpint(g_unlink(path), ==, 0);
  g_free(path);
}

static void
test_loads_logging_config(void)
{
  const gchar *contents =
    "server: {\n"
    "  http_listen = \"127.0.0.1\";\n"
    "  http_port = 8080;\n"
    "};\n"
    "database: {\n"
    "  backend = \"sqlite\";\n"
    "  sqlite_path = \"./var/philatelist.db\";\n"
    "};\n"
    "paths: {\n"
    "  migration_dir = \"./migrations\";\n"
    "  storage_root_dir = \"./var/storage\";\n"
    "};\n"
    "logging: {\n"
    "  level = \"debug\";\n"
    "  targets = [ \"stdout\", \"file\" ];\n"
    "  file = \"/var/log/philatelist/app.log\";\n"
    "  syslog_facility = \"daemon\";\n"
    "};\n";
  gchar *path = write_temp_config(contents);
  PhilatelistConfig *config = NULL;
  GError *error = NULL;

  g_assert_true(philatelist_config_load_file(path, &config, &error));
  g_assert_no_error(error);
  g_assert_cmpstr(config->log_level, ==, "debug");
  g_assert_true(config->log_to_stdout);
  g_assert_true(config->log_to_file);
  g_assert_false(config->log_to_syslog);
  g_assert_cmpstr(config->log_file, ==, "/var/log/philatelist/app.log");
  g_assert_cmpstr(config->log_syslog_facility, ==, "daemon");

  philatelist_config_free(config);
  g_assert_cmpint(g_unlink(path), ==, 0);
  g_free(path);
}

static void
test_logging_defaults_when_section_missing(void)
{
  const gchar *contents =
    "server: {\n"
    "  http_listen = \"127.0.0.1\";\n"
    "  http_port = 8080;\n"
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
  g_assert_null(config->log_level);
  g_assert_true(config->log_to_stdout);
  g_assert_false(config->log_to_file);
  g_assert_false(config->log_to_syslog);

  philatelist_config_free(config);
  g_assert_cmpint(g_unlink(path), ==, 0);
  g_free(path);
}

static void
test_default_config_path_uses_conf_suffix(void)
{
  gchar *path = philatelist_config_default_path();

  g_assert_cmpstr(path, ==, "/etc/philatelist/philatelist.conf");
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
  g_test_add_func("/config/load/loads-without-gemini",
                  test_loads_without_gemini_section);
  g_test_add_func("/config/app/starts-without-gemini",
                  test_app_starts_without_gemini_config);
  g_test_add_func("/config/app/starts-with-gemini",
                  test_app_starts_with_full_gemini_config);
  g_test_add_func("/config/load/rejects-partial-gemini-config",
                  test_rejects_partial_gemini_configuration);
  g_test_add_func("/config/default-path/uses-conf-suffix",
                  test_default_config_path_uses_conf_suffix);
  g_test_add_func("/config/load/loads-limits-overrides",
                  test_loads_limits_overrides);
  g_test_add_func("/config/load/rejects-invalid-limits-values",
                  test_rejects_invalid_limits_values);
  g_test_add_func("/config/load/loads-logging-overrides",
                  test_loads_logging_config);
  g_test_add_func("/config/load/logging-defaults-when-section-missing",
                  test_logging_defaults_when_section_missing);

  return g_test_run();
}
