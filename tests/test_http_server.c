#include <glib.h>
#include <glib/gstdio.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#include <MagickWand/MagickWand.h>

#include "philatelist/auth.h"
#include "philatelist/collection.h"
#include "philatelist/comment.h"
#include "philatelist/migrate.h"
#include "philatelist/http_server.h"
#include "philatelist/render.h"
#include "philatelist/share.h"
#include "philatelist/stamp.h"
#include "philatelist/storage.h"
#include "philatelist/tag.h"
#include "philatelist/thumbnail.h"

static void
init_sqlite_config(PhilatelistConfig *config,
                   const gchar *db_path,
                   const gchar *migration_dir)
{
  memset(config, 0, sizeof(*config));
  config->db_backend = PHILATELIST_DB_BACKEND_SQLITE;
  config->sqlite_path = g_strdup(db_path);
  config->migration_dir = g_strdup(migration_dir);
  config->storage_root_dir = g_strdup_printf("%s.storage", db_path);
  config->template_system_dirs = g_ptr_array_new_with_free_func(g_free);
  config->template_compiled_cache_enabled = TRUE;
  config->template_render_cache_enabled = TRUE;
  config->template_render_cache_entries = 64;
  config->template_render_cache_ttl_sec = 60;
}

static void
clear_inline_config(PhilatelistConfig *config)
{
  g_free(config->sqlite_path);
  g_free(config->migration_dir);
  g_free(config->storage_root_dir);
  if (config->template_system_dirs != NULL) {
    g_ptr_array_unref(config->template_system_dirs);
  }
}

static gchar *
project_migrations_dir(void)
{
  gchar *cwd = g_get_current_dir();
  gchar *dir = g_canonicalize_filename("../migrations", cwd);
  g_free(cwd);
  return dir;
}

static void
split_session_cookie(const gchar *set_cookie,
                    gchar **session_token,
                    gchar **csrf_token,
                    gchar **session_cookie)
{
  gchar **parts = NULL;
  const gchar *raw = NULL;
  const gchar *separator = NULL;

  g_return_if_fail(session_token != NULL);
  g_return_if_fail(csrf_token != NULL);
  g_return_if_fail(session_cookie != NULL);

  *session_token = NULL;
  *csrf_token = NULL;
  *session_cookie = NULL;

  if (set_cookie == NULL) {
    return;
  }

  parts = g_strsplit(set_cookie, ";", 2);
  if (parts == NULL || parts[0] == NULL) {
    g_strfreev(parts);
    return;
  }

  raw = parts[0];
  if (g_str_has_prefix(raw, "philatelist_session=")) {
    raw += strlen("philatelist_session=");
  } else {
    g_strfreev(parts);
    return;
  }

  *session_cookie = g_strdup(raw);
  *session_token = g_strdup(raw);
  separator = g_strstr_len(raw, -1, ".");
  if (separator != NULL) {
    *csrf_token = g_strdup(separator + 1);
  } else {
    *csrf_token = g_strdup(raw);
  }

  g_strfreev(parts);
}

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

static void
init_http_bind_config(PhilatelistConfig *config,
                     const gchar *listen,
                     guint port)
{
  memset(config, 0, sizeof(*config));
  config->http_listen = g_strdup(listen);
  config->http_port = port;
}

static void
clear_http_bind_config(PhilatelistConfig *config)
{
  g_free(config->http_listen);
}

static void
init_request(PhilatelistHttpRequest *request,
             const gchar *method,
             const gchar *path)
{
  request->method = method;
  request->path = path;
  request->form_fields = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, g_free);
  request->cookies = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, g_free);
  request->query_params = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, g_free);
  request->file_fields = g_hash_table_new_full(g_str_hash,
                                               g_str_equal,
                                               g_free,
                                               (GDestroyNotify) g_ptr_array_unref);
}

/* 向 file_fields 追加一个上传文件（每个字段名对应一个 upload 列表，支持多文件）。 */
static void
request_add_file(PhilatelistHttpRequest *request, const gchar *key, PhilatelistHttpUpload *upload)
{
  GPtrArray *uploads = g_hash_table_lookup(request->file_fields, key);

  if (uploads == NULL) {
    uploads = g_ptr_array_new_with_free_func((GDestroyNotify) philatelist_http_upload_free);
    g_hash_table_insert(request->file_fields, g_strdup(key), uploads);
  }
  g_ptr_array_add(uploads, upload);
}

static void
clear_request(PhilatelistHttpRequest *request)
{
  if (request->form_fields != NULL) {
    g_hash_table_unref(request->form_fields);
  }
  if (request->cookies != NULL) {
    g_hash_table_unref(request->cookies);
  }
  if (request->query_params != NULL) {
    g_hash_table_unref(request->query_params);
  }
  if (request->file_fields != NULL) {
    g_hash_table_unref(request->file_fields);
  }
}

static void
test_admin_can_create_password_protected_share_link(void)
{
  gchar *db_path = g_build_filename(g_get_tmp_dir(), "philatelist-http-share-create.db", NULL);
  gchar *migration_dir = project_migrations_dir();
  PhilatelistConfig config;
  PhilatelistHttpRequest login_request = { 0 };
  PhilatelistHttpRequest share_request = { 0 };
  PhilatelistHttpResponse login_response = { 0 };
  PhilatelistHttpResponse share_response = { 0 };
  gchar *cookie_value = NULL;
  gchar *session_token = NULL;
  gchar *csrf_token = NULL;
  gchar *session_cookie = NULL;
  GError *error = NULL;

  g_remove(db_path);
  init_sqlite_config(&config, db_path, migration_dir);
  g_assert_true(philatelist_migrate_apply_pending(&config, NULL, &error));
  g_assert_no_error(error);
  g_assert_true(philatelist_auth_create_admin(&config, "admin", "password123", &error));
  g_assert_no_error(error);
  g_assert_true(philatelist_collection_create(&config,
                                              "private-album",
                                              "Private Album",
                                              "Share only",
                                              FALSE,
                                              NULL,
                                              &error));
  g_assert_no_error(error);

  init_request(&login_request, "POST", "/admin/login");
  g_hash_table_insert(login_request.form_fields, g_strdup("username"), g_strdup("admin"));
  g_hash_table_insert(login_request.form_fields, g_strdup("password"), g_strdup("password123"));
  g_assert_true(philatelist_http_dispatch_request(&config, &login_request, &login_response));
  cookie_value = g_strdup(g_hash_table_lookup(login_response.headers, "Set-Cookie"));
  g_assert_nonnull(cookie_value);
  split_session_cookie(cookie_value, &session_token, &csrf_token, &session_cookie);
  g_assert_nonnull(session_token);
  g_assert_nonnull(csrf_token);

  init_request(&share_request, "POST", "/admin/collections/private-album/shares");
  g_hash_table_insert(share_request.cookies,
                      g_strdup("philatelist_session"),
                      g_strdup(session_cookie));
  g_hash_table_insert(share_request.form_fields, g_strdup("csrf_token"), g_strdup(csrf_token));
  g_hash_table_insert(share_request.form_fields, g_strdup("password"), g_strdup("share-password-123"));
  g_assert_true(philatelist_http_dispatch_request(&config, &share_request, &share_response));
  g_assert_cmpuint(share_response.status_code, ==, 200);
  g_assert_nonnull(g_strstr_len(share_response.body, -1, "/share/"));

  clear_request(&login_request);
  clear_request(&share_request);
  philatelist_http_response_clear(&login_response);
  philatelist_http_response_clear(&share_response);
  g_free(session_token);
  g_free(csrf_token);
  g_free(session_cookie);
  g_free(cookie_value);
  clear_inline_config(&config);
  g_assert_cmpint(g_remove(db_path), ==, 0);
  g_free(db_path);
  g_free(migration_dir);
}

static void
test_share_password_form_and_unlock_private_collection(void)
{
  gchar *db_path = g_build_filename(g_get_tmp_dir(), "philatelist-http-share-open.db", NULL);
  gchar *migration_dir = project_migrations_dir();
  PhilatelistConfig config;
  PhilatelistHttpRequest form_request = { 0 };
  PhilatelistHttpRequest unlock_request = { 0 };
  PhilatelistHttpResponse form_response = { 0 };
  PhilatelistHttpResponse unlock_response = { 0 };
  gint64 collection_id = 0;
  gchar *share_token = NULL;
  gchar *share_path = NULL;
  GError *error = NULL;

  g_remove(db_path);
  init_sqlite_config(&config, db_path, migration_dir);
  g_assert_true(philatelist_migrate_apply_pending(&config, NULL, &error));
  g_assert_no_error(error);
  g_assert_true(philatelist_collection_create(&config,
                                              "private-album",
                                              "Private Album",
                                              "Hidden collection",
                                              FALSE,
                                              &collection_id,
                                              &error));
  g_assert_no_error(error);
  g_assert_true(philatelist_stamp_create(&config,
                                         collection_id,
                                         "Hidden Stamp",
                                         "Only via share",
                                         "",
                                         NULL,
                                         &error));
  g_assert_no_error(error);
  g_assert_true(philatelist_share_create_collection_link(&config,
                                                         collection_id,
                                                         "share-password-123",
                                                         NULL,
                                                         &share_token,
                                                         &error));
  g_assert_no_error(error);
  share_path = g_strdup_printf("/share/%s", share_token);

  init_request(&form_request, "GET", share_path);
  g_assert_true(philatelist_http_dispatch_request(&config, &form_request, &form_response));
  g_assert_cmpuint(form_response.status_code, ==, 200);
  g_assert_nonnull(g_strstr_len(form_response.body, -1, "name=\"password\""));

  init_request(&unlock_request, "POST", share_path);
  g_hash_table_insert(unlock_request.form_fields, g_strdup("password"), g_strdup("share-password-123"));
  g_assert_true(philatelist_http_dispatch_request(&config, &unlock_request, &unlock_response));
  g_assert_cmpuint(unlock_response.status_code, ==, 200);
  g_assert_nonnull(g_strstr_len(unlock_response.body, -1, "Private Album"));
  g_assert_nonnull(g_strstr_len(unlock_response.body, -1, "Hidden Stamp"));

  clear_request(&form_request);
  clear_request(&unlock_request);
  philatelist_http_response_clear(&form_response);
  philatelist_http_response_clear(&unlock_response);
  clear_inline_config(&config);
  g_assert_cmpint(g_remove(db_path), ==, 0);
  g_free(share_token);
  g_free(share_path);
  g_free(db_path);
  g_free(migration_dir);
}

static void
test_dispatches_public_homepage(void)
{
  PhilatelistHttpRequest request = { 0 };
  PhilatelistHttpResponse response = { 0 };

  init_request(&request, "GET", "/");
  g_assert_true(philatelist_http_dispatch_request(NULL, &request, &response));
  g_assert_cmpuint(response.status_code, ==, 200);
  g_assert_cmpstr(response.content_type, ==, "text/html; charset=utf-8");
  g_assert_nonnull(g_strstr_len(response.body, -1, "Philatelist"));

  clear_request(&request);
  philatelist_http_response_clear(&response);
}

static void
test_dispatches_admin_login_form(void)
{
  PhilatelistHttpRequest request = { 0 };
  PhilatelistHttpResponse response = { 0 };

  init_request(&request, "GET", "/admin/login");
  g_assert_true(philatelist_http_dispatch_request(NULL, &request, &response));
  g_assert_cmpuint(response.status_code, ==, 200);
  g_assert_nonnull(g_strstr_len(response.body, -1, "action=\"/admin/login\""));

  clear_request(&request);
  philatelist_http_response_clear(&response);
}

static void
test_rejects_invalid_admin_login_post(void)
{
  gchar *db_path = g_build_filename(g_get_tmp_dir(), "philatelist-http-login-invalid.db", NULL);
  gchar *migration_dir = project_migrations_dir();
  PhilatelistConfig config;
  PhilatelistHttpRequest request = { 0 };
  PhilatelistHttpResponse response = { 0 };
  GError *error = NULL;

  g_remove(db_path);
  init_sqlite_config(&config, db_path, migration_dir);
  g_assert_true(philatelist_migrate_apply_pending(&config, NULL, &error));
  g_assert_no_error(error);

  init_request(&request, "POST", "/admin/login");
  g_hash_table_insert(request.form_fields, g_strdup("username"), g_strdup("admin"));
  g_hash_table_insert(request.form_fields, g_strdup("password"), g_strdup("wrong-password"));
  g_assert_true(philatelist_http_dispatch_request(&config, &request, &response));
  g_assert_cmpuint(response.status_code, ==, 401);
  g_assert_nonnull(g_strstr_len(response.body, -1, "管理登录"));

  clear_request(&request);
  philatelist_http_response_clear(&response);
  clear_inline_config(&config);
  g_assert_cmpint(g_remove(db_path), ==, 0);
  g_free(db_path);
  g_free(migration_dir);
}

static void
test_logs_in_admin_and_sets_session_cookie(void)
{
  gchar *db_path = g_build_filename(g_get_tmp_dir(), "philatelist-http-login-success.db", NULL);
  gchar *migration_dir = project_migrations_dir();
  PhilatelistConfig config;
  PhilatelistHttpRequest request = { 0 };
  PhilatelistHttpResponse response = { 0 };
  const gchar *set_cookie = NULL;
  GError *error = NULL;

  g_remove(db_path);
  init_sqlite_config(&config, db_path, migration_dir);
  g_assert_true(philatelist_migrate_apply_pending(&config, NULL, &error));
  g_assert_no_error(error);
  g_assert_true(philatelist_auth_create_admin(&config, "admin", "password123", &error));
  g_assert_no_error(error);

  init_request(&request, "POST", "/admin/login");
  g_hash_table_insert(request.form_fields, g_strdup("username"), g_strdup("admin"));
  g_hash_table_insert(request.form_fields, g_strdup("password"), g_strdup("password123"));
  g_assert_true(philatelist_http_dispatch_request(&config, &request, &response));
  g_assert_cmpuint(response.status_code, ==, 303);
  g_assert_nonnull(response.headers);
  g_assert_cmpstr(g_hash_table_lookup(response.headers, "Location"), ==, "/admin");
  set_cookie = g_hash_table_lookup(response.headers, "Set-Cookie");
  g_assert_nonnull(set_cookie);
  g_assert_nonnull(g_strstr_len(set_cookie, -1, "philatelist_session="));

  clear_request(&request);
  philatelist_http_response_clear(&response);
  clear_inline_config(&config);
  g_assert_cmpint(g_remove(db_path), ==, 0);
  g_free(db_path);
  g_free(migration_dir);
}

static void
test_requires_session_cookie_for_admin_page(void)
{
  gchar *db_path = g_build_filename(g_get_tmp_dir(), "philatelist-http-admin-page.db", NULL);
  gchar *migration_dir = project_migrations_dir();
  PhilatelistConfig config;
  PhilatelistHttpRequest request = { 0 };
  PhilatelistHttpResponse response = { 0 };
  GError *error = NULL;

  g_remove(db_path);
  init_sqlite_config(&config, db_path, migration_dir);
  g_assert_true(philatelist_migrate_apply_pending(&config, NULL, &error));
  g_assert_no_error(error);

  init_request(&request, "GET", "/admin");
  g_assert_true(philatelist_http_dispatch_request(&config, &request, &response));
  g_assert_cmpuint(response.status_code, ==, 303);
  g_assert_cmpstr(g_hash_table_lookup(response.headers, "Location"), ==, "/admin/login");

  clear_request(&request);
  philatelist_http_response_clear(&response);
  clear_inline_config(&config);
  g_assert_cmpint(g_remove(db_path), ==, 0);
  g_free(db_path);
  g_free(migration_dir);
}

static void
test_allows_admin_page_with_valid_session_cookie(void)
{
  gchar *db_path = g_build_filename(g_get_tmp_dir(), "philatelist-http-admin-session.db", NULL);
  gchar *migration_dir = project_migrations_dir();
  PhilatelistConfig config;
  PhilatelistHttpRequest login_request = { 0 };
  PhilatelistHttpRequest admin_request = { 0 };
  PhilatelistHttpResponse login_response = { 0 };
  PhilatelistHttpResponse admin_response = { 0 };
  gchar *cookie_value = NULL;
  gchar *session_token = NULL;
  gchar *csrf_token = NULL;
  gchar *session_cookie = NULL;
  GError *error = NULL;

  g_remove(db_path);
  init_sqlite_config(&config, db_path, migration_dir);
  g_assert_true(philatelist_migrate_apply_pending(&config, NULL, &error));
  g_assert_no_error(error);
  g_assert_true(philatelist_auth_create_admin(&config, "admin", "password123", &error));
  g_assert_no_error(error);

  init_request(&login_request, "POST", "/admin/login");
  g_hash_table_insert(login_request.form_fields, g_strdup("username"), g_strdup("admin"));
  g_hash_table_insert(login_request.form_fields, g_strdup("password"), g_strdup("password123"));
  g_assert_true(philatelist_http_dispatch_request(&config, &login_request, &login_response));
  g_assert_cmpuint(login_response.status_code, ==, 303);
  cookie_value = g_strdup(g_hash_table_lookup(login_response.headers, "Set-Cookie"));
  g_assert_nonnull(cookie_value);
  split_session_cookie(cookie_value, &session_token, &csrf_token, &session_cookie);
  g_assert_nonnull(session_token);
  g_assert_nonnull(csrf_token);

  init_request(&admin_request, "GET", "/admin");
  g_hash_table_insert(admin_request.cookies,
                      g_strdup("philatelist_session"),
                      g_strdup(session_cookie));
  g_assert_true(philatelist_http_dispatch_request(&config, &admin_request, &admin_response));
  g_assert_cmpuint(admin_response.status_code, ==, 200);
  g_assert_nonnull(g_strstr_len(admin_response.body, -1, "Admin"));
  g_assert_nonnull(g_strstr_len(admin_response.body, -1, "csrf_token"));
  g_assert_nonnull(g_strstr_len(admin_response.body, -1, "/admin/logout"));

  g_free(session_token);
  g_free(csrf_token);
  g_free(session_cookie);
  g_free(cookie_value);
  clear_request(&login_request);
  clear_request(&admin_request);
  philatelist_http_response_clear(&login_response);
  philatelist_http_response_clear(&admin_response);
  clear_inline_config(&config);
  g_assert_cmpint(g_remove(db_path), ==, 0);
  g_free(db_path);
  g_free(migration_dir);
}

static void
test_rejects_admin_collection_create_without_csrf(void)
{
  gchar *db_path = g_build_filename(g_get_tmp_dir(), "philatelist-http-csrf-missing.db", NULL);
  gchar *migration_dir = project_migrations_dir();
  PhilatelistConfig config;
  PhilatelistHttpRequest login_request = { 0 };
  PhilatelistHttpRequest create_request = { 0 };
  PhilatelistHttpResponse login_response = { 0 };
  PhilatelistHttpResponse create_response = { 0 };
  gchar *cookie_value = NULL;
  gchar *session_token = NULL;
  gchar *csrf_token = NULL;
  gchar *session_cookie = NULL;
  GError *error = NULL;

  g_remove(db_path);
  init_sqlite_config(&config, db_path, migration_dir);
  g_assert_true(philatelist_migrate_apply_pending(&config, NULL, &error));
  g_assert_no_error(error);
  g_assert_true(philatelist_auth_create_admin(&config, "admin", "password123", &error));
  g_assert_no_error(error);

  init_request(&login_request, "POST", "/admin/login");
  g_hash_table_insert(login_request.form_fields, g_strdup("username"), g_strdup("admin"));
  g_hash_table_insert(login_request.form_fields, g_strdup("password"), g_strdup("password123"));
  g_assert_true(philatelist_http_dispatch_request(&config, &login_request, &login_response));
  cookie_value = g_strdup(g_hash_table_lookup(login_response.headers, "Set-Cookie"));
  g_assert_nonnull(cookie_value);
  split_session_cookie(cookie_value, &session_token, &csrf_token, &session_cookie);
  g_assert_nonnull(session_token);
  g_assert_nonnull(csrf_token);

  init_request(&create_request, "POST", "/admin/collections");
  g_hash_table_insert(create_request.cookies,
                      g_strdup("philatelist_session"),
                      g_strdup(session_cookie));
  g_hash_table_insert(create_request.form_fields, g_strdup("slug"), g_strdup("china-1900"));
  g_hash_table_insert(create_request.form_fields, g_strdup("title"), g_strdup("China 1900"));
  g_hash_table_insert(create_request.form_fields, g_strdup("description"), g_strdup("csrf missing"));
  g_hash_table_insert(create_request.form_fields, g_strdup("is_public"), g_strdup("1"));
  g_assert_true(philatelist_http_dispatch_request(&config, &create_request, &create_response));
  g_assert_cmpuint(create_response.status_code, ==, 403);

  clear_request(&login_request);
  clear_request(&create_request);
  philatelist_http_response_clear(&login_response);
  philatelist_http_response_clear(&create_response);
  g_free(session_token);
  g_free(csrf_token);
  g_free(session_cookie);
  g_free(cookie_value);
  clear_inline_config(&config);
  g_assert_cmpint(g_remove(db_path), ==, 0);
  g_free(db_path);
  g_free(migration_dir);
}

static void
test_logout_revokes_session_cookie(void)
{
  gchar *db_path = g_build_filename(g_get_tmp_dir(), "philatelist-http-logout.db", NULL);
  gchar *migration_dir = project_migrations_dir();
  PhilatelistConfig config;
  PhilatelistHttpRequest login_request = { 0 };
  PhilatelistHttpRequest logout_request = { 0 };
  PhilatelistHttpRequest admin_request = { 0 };
  PhilatelistHttpResponse login_response = { 0 };
  PhilatelistHttpResponse logout_response = { 0 };
  PhilatelistHttpResponse admin_response = { 0 };
  gchar *cookie_value = NULL;
  gchar *session_token = NULL;
  gchar *csrf_token = NULL;
  const gchar *expired_cookie = NULL;
  gchar *session_cookie = NULL;
  GError *error = NULL;

  g_remove(db_path);
  init_sqlite_config(&config, db_path, migration_dir);
  g_assert_true(philatelist_migrate_apply_pending(&config, NULL, &error));
  g_assert_no_error(error);
  g_assert_true(philatelist_auth_create_admin(&config, "admin", "password123", &error));
  g_assert_no_error(error);

  init_request(&login_request, "POST", "/admin/login");
  g_hash_table_insert(login_request.form_fields, g_strdup("username"), g_strdup("admin"));
  g_hash_table_insert(login_request.form_fields, g_strdup("password"), g_strdup("password123"));
  g_assert_true(philatelist_http_dispatch_request(&config, &login_request, &login_response));
  cookie_value = g_strdup(g_hash_table_lookup(login_response.headers, "Set-Cookie"));
  g_assert_nonnull(cookie_value);
  split_session_cookie(cookie_value, &session_token, &csrf_token, &session_cookie);
  g_assert_nonnull(session_token);
  g_assert_nonnull(csrf_token);

  init_request(&logout_request, "POST", "/admin/logout");
  g_hash_table_insert(logout_request.cookies,
                      g_strdup("philatelist_session"),
                      g_strdup(session_cookie));
  g_hash_table_insert(logout_request.form_fields,
                      g_strdup("csrf_token"),
                      g_strdup(csrf_token));
  g_assert_true(philatelist_http_dispatch_request(&config, &logout_request, &logout_response));
  g_assert_cmpuint(logout_response.status_code, ==, 303);
  g_assert_cmpstr(g_hash_table_lookup(logout_response.headers, "Location"), ==, "/admin/login");
  expired_cookie = g_hash_table_lookup(logout_response.headers, "Set-Cookie");
  g_assert_nonnull(expired_cookie);
  g_assert_nonnull(g_strstr_len(expired_cookie, -1, "Max-Age=0"));

  init_request(&admin_request, "GET", "/admin");
  g_hash_table_insert(admin_request.cookies,
                      g_strdup("philatelist_session"),
                      g_strdup(session_cookie));
  g_assert_true(philatelist_http_dispatch_request(&config, &admin_request, &admin_response));
  g_assert_cmpuint(admin_response.status_code, ==, 303);
  g_assert_cmpstr(g_hash_table_lookup(admin_response.headers, "Location"), ==, "/admin/login");

  clear_request(&login_request);
  clear_request(&logout_request);
  clear_request(&admin_request);
  philatelist_http_response_clear(&login_response);
  philatelist_http_response_clear(&logout_response);
  philatelist_http_response_clear(&admin_response);
  g_free(session_token);
  g_free(csrf_token);
  g_free(session_cookie);
  g_free(cookie_value);
  clear_inline_config(&config);
  g_assert_cmpint(g_remove(db_path), ==, 0);
  g_free(db_path);
  g_free(migration_dir);
}

static void
test_admin_can_edit_collection(void)
{
  gchar *db_path = g_build_filename(g_get_tmp_dir(), "philatelist-http-collection-edit.db", NULL);
  gchar *migration_dir = project_migrations_dir();
  PhilatelistConfig config;
  PhilatelistHttpRequest login_request = { 0 };
  PhilatelistHttpRequest edit_form_request = { 0 };
  PhilatelistHttpRequest update_request = { 0 };
  PhilatelistHttpRequest detail_request = { 0 };
  PhilatelistHttpResponse login_response = { 0 };
  PhilatelistHttpResponse edit_form_response = { 0 };
  PhilatelistHttpResponse update_response = { 0 };
  PhilatelistHttpResponse detail_response = { 0 };
  gchar *cookie_value = NULL;
  gchar *session_token = NULL;
  gchar *csrf_token = NULL;
  gchar *session_cookie = NULL;
  GError *error = NULL;

  g_remove(db_path);
  init_sqlite_config(&config, db_path, migration_dir);
  g_assert_true(philatelist_migrate_apply_pending(&config, NULL, &error));
  g_assert_no_error(error);
  g_assert_true(philatelist_auth_create_admin(&config, "admin", "password123", &error));
  g_assert_no_error(error);
  g_assert_true(philatelist_collection_create(&config,
                                              "china-1897",
                                              "China 1897",
                                              "Original description",
                                              TRUE,
                                              NULL,
                                              &error));
  g_assert_no_error(error);

  init_request(&login_request, "POST", "/admin/login");
  g_hash_table_insert(login_request.form_fields, g_strdup("username"), g_strdup("admin"));
  g_hash_table_insert(login_request.form_fields, g_strdup("password"), g_strdup("password123"));
  g_assert_true(philatelist_http_dispatch_request(&config, &login_request, &login_response));
  cookie_value = g_strdup(g_hash_table_lookup(login_response.headers, "Set-Cookie"));
  g_assert_nonnull(cookie_value);
  split_session_cookie(cookie_value, &session_token, &csrf_token, &session_cookie);
  g_assert_nonnull(session_token);
  g_assert_nonnull(csrf_token);

  init_request(&edit_form_request, "GET", "/admin/collections/china-1897/edit");
  g_hash_table_insert(edit_form_request.cookies,
                      g_strdup("philatelist_session"),
                      g_strdup(session_cookie));
  g_assert_true(philatelist_http_dispatch_request(&config, &edit_form_request, &edit_form_response));
  g_assert_cmpuint(edit_form_response.status_code, ==, 200);
  g_assert_nonnull(g_strstr_len(edit_form_response.body, -1, "value=\"china-1897\""));
  g_assert_nonnull(g_strstr_len(edit_form_response.body, -1, "Original description"));
  g_assert_nonnull(g_strstr_len(edit_form_response.body, -1, "/admin/collections/china-1897/update"));

  init_request(&update_request, "POST", "/admin/collections/china-1897/update");
  g_hash_table_insert(update_request.cookies,
                      g_strdup("philatelist_session"),
                      g_strdup(session_cookie));
  g_hash_table_insert(update_request.form_fields,
                      g_strdup("csrf_token"),
                      g_strdup(csrf_token));
  g_hash_table_insert(update_request.form_fields, g_strdup("slug"), g_strdup("china-revenue"));
  g_hash_table_insert(update_request.form_fields, g_strdup("title"), g_strdup("China Revenue"));
  g_hash_table_insert(update_request.form_fields, g_strdup("description"), g_strdup("Updated description"));
  g_hash_table_insert(update_request.form_fields, g_strdup("is_public"), g_strdup("1"));
  g_assert_true(philatelist_http_dispatch_request(&config, &update_request, &update_response));
  g_assert_cmpuint(update_response.status_code, ==, 303);
  g_assert_cmpstr(g_hash_table_lookup(update_response.headers, "Location"), ==, "/admin");

  init_request(&detail_request, "GET", "/collections/china-revenue");
  g_assert_true(philatelist_http_dispatch_request(&config, &detail_request, &detail_response));
  g_assert_cmpuint(detail_response.status_code, ==, 200);
  g_assert_nonnull(g_strstr_len(detail_response.body, -1, "China Revenue"));
  g_assert_nonnull(g_strstr_len(detail_response.body, -1, "Updated description"));

  clear_request(&login_request);
  clear_request(&edit_form_request);
  clear_request(&update_request);
  clear_request(&detail_request);
  philatelist_http_response_clear(&login_response);
  philatelist_http_response_clear(&edit_form_response);
  philatelist_http_response_clear(&update_response);
  philatelist_http_response_clear(&detail_response);
  g_free(session_token);
  g_free(csrf_token);
  g_free(session_cookie);
  g_free(cookie_value);
  clear_inline_config(&config);
  g_assert_cmpint(g_remove(db_path), ==, 0);
  g_free(db_path);
  g_free(migration_dir);
}

static void
test_admin_can_delete_collection(void)
{
  gchar *db_path = g_build_filename(g_get_tmp_dir(), "philatelist-http-collection-delete.db", NULL);
  gchar *migration_dir = project_migrations_dir();
  PhilatelistConfig config;
  PhilatelistHttpRequest login_request = { 0 };
  PhilatelistHttpRequest delete_request = { 0 };
  PhilatelistHttpRequest detail_request = { 0 };
  PhilatelistHttpResponse login_response = { 0 };
  PhilatelistHttpResponse delete_response = { 0 };
  PhilatelistHttpResponse detail_response = { 0 };
  gchar *cookie_value = NULL;
  gchar *session_token = NULL;
  gchar *csrf_token = NULL;
  gchar *session_cookie = NULL;
  gint64 collection_id = 0;
  GError *error = NULL;

  g_remove(db_path);
  init_sqlite_config(&config, db_path, migration_dir);
  g_assert_true(philatelist_migrate_apply_pending(&config, NULL, &error));
  g_assert_no_error(error);
  g_assert_true(philatelist_auth_create_admin(&config, "admin", "password123", &error));
  g_assert_no_error(error);
  g_assert_true(philatelist_collection_create(&config,
                                              "china-1897",
                                              "China 1897",
                                              "Delete me",
                                              TRUE,
                                              &collection_id,
                                              &error));
  g_assert_no_error(error);
  g_assert_true(philatelist_stamp_create(&config,
                                         collection_id,
                                         "Red Revenue",
                                         "Classic issue",
                                         "",
                                         NULL,
                                         &error));
  g_assert_no_error(error);

  init_request(&login_request, "POST", "/admin/login");
  g_hash_table_insert(login_request.form_fields, g_strdup("username"), g_strdup("admin"));
  g_hash_table_insert(login_request.form_fields, g_strdup("password"), g_strdup("password123"));
  g_assert_true(philatelist_http_dispatch_request(&config, &login_request, &login_response));
  cookie_value = g_strdup(g_hash_table_lookup(login_response.headers, "Set-Cookie"));
  g_assert_nonnull(cookie_value);
  split_session_cookie(cookie_value, &session_token, &csrf_token, &session_cookie);
  g_assert_nonnull(session_token);
  g_assert_nonnull(csrf_token);

  init_request(&delete_request, "POST", "/admin/collections/china-1897/delete");
  g_hash_table_insert(delete_request.cookies,
                      g_strdup("philatelist_session"),
                      g_strdup(session_cookie));
  g_hash_table_insert(delete_request.form_fields,
                      g_strdup("csrf_token"),
                      g_strdup(csrf_token));
  g_assert_true(philatelist_http_dispatch_request(&config, &delete_request, &delete_response));
  g_assert_cmpuint(delete_response.status_code, ==, 303);
  g_assert_cmpstr(g_hash_table_lookup(delete_response.headers, "Location"), ==, "/admin");

  init_request(&detail_request, "GET", "/collections/china-1897");
  g_assert_true(philatelist_http_dispatch_request(&config, &detail_request, &detail_response));
  g_assert_cmpuint(detail_response.status_code, ==, 404);

  clear_request(&login_request);
  clear_request(&delete_request);
  clear_request(&detail_request);
  philatelist_http_response_clear(&login_response);
  philatelist_http_response_clear(&delete_response);
  philatelist_http_response_clear(&detail_response);
  g_free(session_token);
  g_free(csrf_token);
  g_free(session_cookie);
  g_free(cookie_value);
  clear_inline_config(&config);
  g_assert_cmpint(g_remove(db_path), ==, 0);
  g_free(db_path);
  g_free(migration_dir);
}

static void
test_admin_can_view_collection_history_and_restore_revision(void)
{
  gchar *db_path = g_build_filename(g_get_tmp_dir(), "philatelist-http-collection-history.db", NULL);
  gchar *migration_dir = project_migrations_dir();
  PhilatelistConfig config;
  PhilatelistHttpRequest login_request = { 0 };
  PhilatelistHttpRequest history_request = { 0 };
  PhilatelistHttpRequest restore_request = { 0 };
  PhilatelistHttpRequest restored_detail_request = { 0 };
  PhilatelistHttpResponse login_response = { 0 };
  PhilatelistHttpResponse history_response = { 0 };
  PhilatelistHttpResponse restore_response = { 0 };
  PhilatelistHttpResponse restored_detail_response = { 0 };
  GPtrArray *revisions = NULL;
  gchar *cookie_value = NULL;
  gchar *session_token = NULL;
  gchar *csrf_token = NULL;
  gchar *session_cookie = NULL;
  gboolean updated = FALSE;
  GError *error = NULL;
  gint64 restore_revision_id = 0;

  g_remove(db_path);
  init_sqlite_config(&config, db_path, migration_dir);
  g_assert_true(philatelist_migrate_apply_pending(&config, NULL, &error));
  g_assert_no_error(error);
  g_assert_true(philatelist_auth_create_admin(&config, "admin", "password123", &error));
  g_assert_no_error(error);
  g_assert_true(philatelist_collection_create(&config,
                                              "china-1897",
                                              "China 1897",
                                              "Original description",
                                              TRUE,
                                              NULL,
                                              &error));
  g_assert_no_error(error);
  g_assert_true(philatelist_collection_update(&config,
                                              "china-1897",
                                              "china-revenue",
                                              "China Revenue",
                                              "Updated description",
                                              FALSE,
                                              &updated,
                                              &error));
  g_assert_no_error(error);
  g_assert_true(updated);

  revisions = philatelist_collection_revision_list(&config, "china-revenue", &error);
  g_assert_no_error(error);
  g_assert_nonnull(revisions);
  g_assert_cmpuint(revisions->len, ==, 2);
  restore_revision_id = ((PhilatelistCollectionRevision *) g_ptr_array_index(revisions, 1))->id;

  init_request(&login_request, "POST", "/admin/login");
  g_hash_table_insert(login_request.form_fields, g_strdup("username"), g_strdup("admin"));
  g_hash_table_insert(login_request.form_fields, g_strdup("password"), g_strdup("password123"));
  g_assert_true(philatelist_http_dispatch_request(&config, &login_request, &login_response));
  cookie_value = g_strdup(g_hash_table_lookup(login_response.headers, "Set-Cookie"));
  g_assert_nonnull(cookie_value);
  split_session_cookie(cookie_value, &session_token, &csrf_token, &session_cookie);
  g_assert_nonnull(session_token);
  g_assert_nonnull(csrf_token);

  init_request(&history_request, "GET", "/admin/collections/china-revenue/history");
  g_hash_table_insert(history_request.cookies,
                      g_strdup("philatelist_session"),
                      g_strdup(session_cookie));
  g_assert_true(philatelist_http_dispatch_request(&config, &history_request, &history_response));
  g_assert_cmpuint(history_response.status_code, ==, 200);
  g_assert_nonnull(g_strstr_len(history_response.body, -1, "修订历史"));
  g_assert_nonnull(g_strstr_len(history_response.body, -1, "restore"));

  init_request(&restore_request, "POST", g_strdup_printf("/admin/collection-revisions/%" G_GINT64_FORMAT "/restore", restore_revision_id));
  g_hash_table_insert(restore_request.cookies,
                      g_strdup("philatelist_session"),
                      g_strdup(session_cookie));
  g_hash_table_insert(restore_request.form_fields,
                      g_strdup("csrf_token"),
                      g_strdup(csrf_token));
  g_assert_true(philatelist_http_dispatch_request(&config, &restore_request, &restore_response));
  g_assert_cmpuint(restore_response.status_code, ==, 303);
  g_assert_cmpstr(g_hash_table_lookup(restore_response.headers, "Location"), ==, "/admin");

  init_request(&restored_detail_request, "GET", "/collections/china-1897");
  g_assert_true(philatelist_http_dispatch_request(&config, &restored_detail_request, &restored_detail_response));
  g_assert_cmpuint(restored_detail_response.status_code, ==, 200);
  g_assert_nonnull(g_strstr_len(restored_detail_response.body, -1, "China 1897"));
  g_assert_nonnull(g_strstr_len(restored_detail_response.body, -1, "Original description"));

  g_ptr_array_unref(revisions);
  clear_request(&login_request);
  clear_request(&history_request);
  clear_request(&restore_request);
  clear_request(&restored_detail_request);
  philatelist_http_response_clear(&login_response);
  philatelist_http_response_clear(&history_response);
  philatelist_http_response_clear(&restore_response);
  philatelist_http_response_clear(&restored_detail_response);
  g_free(session_token);
  g_free(csrf_token);
  g_free(session_cookie);
  g_free(cookie_value);
  clear_inline_config(&config);
  g_assert_cmpint(g_remove(db_path), ==, 0);
  g_free(db_path);
  g_free(migration_dir);
}

static void
test_admin_can_create_collection_and_stamp_and_public_pages_show_them(void)
{
  gchar *db_path = g_build_filename(g_get_tmp_dir(), "philatelist-http-collection.db", NULL);
  gchar *migration_dir = project_migrations_dir();
  PhilatelistConfig config;
  PhilatelistHttpRequest login_request = { 0 };
  PhilatelistHttpRequest create_request = { 0 };
  PhilatelistHttpRequest create_stamp_request = { 0 };
  PhilatelistHttpRequest create_tag_request = { 0 };
  PhilatelistHttpRequest list_request = { 0 };
  PhilatelistHttpRequest detail_request = { 0 };
  PhilatelistHttpRequest stamp_detail_request = { 0 };
  PhilatelistHttpRequest tag_detail_request = { 0 };
  PhilatelistHttpResponse login_response = { 0 };
  PhilatelistHttpResponse create_response = { 0 };
  PhilatelistHttpResponse create_stamp_response = { 0 };
  PhilatelistHttpResponse create_tag_response = { 0 };
  PhilatelistHttpResponse list_response = { 0 };
  PhilatelistHttpResponse detail_response = { 0 };
  PhilatelistHttpResponse stamp_detail_response = { 0 };
  PhilatelistHttpResponse tag_detail_response = { 0 };
  gchar *cookie_value = NULL;
  gchar *session_token = NULL;
  gchar *csrf_token = NULL;
  gchar *session_cookie = NULL;
  GError *error = NULL;

  g_remove(db_path);
  init_sqlite_config(&config, db_path, migration_dir);
  g_assert_true(philatelist_migrate_apply_pending(&config, NULL, &error));
  g_assert_no_error(error);
  g_assert_true(philatelist_auth_create_admin(&config, "admin", "password123", &error));
  g_assert_no_error(error);

  init_request(&login_request, "POST", "/admin/login");
  g_hash_table_insert(login_request.form_fields, g_strdup("username"), g_strdup("admin"));
  g_hash_table_insert(login_request.form_fields, g_strdup("password"), g_strdup("password123"));
  g_assert_true(philatelist_http_dispatch_request(&config, &login_request, &login_response));
  cookie_value = g_strdup(g_hash_table_lookup(login_response.headers, "Set-Cookie"));
  g_assert_nonnull(cookie_value);
  split_session_cookie(cookie_value, &session_token, &csrf_token, &session_cookie);
  g_assert_nonnull(session_token);
  g_assert_nonnull(csrf_token);

  init_request(&create_request, "POST", "/admin/collections");
  g_hash_table_insert(create_request.cookies,
                      g_strdup("philatelist_session"),
                      g_strdup(session_cookie));
  g_hash_table_insert(create_request.form_fields,
                      g_strdup("csrf_token"),
                      g_strdup(csrf_token));
  g_hash_table_insert(create_request.form_fields, g_strdup("slug"), g_strdup("china-1897"));
  g_hash_table_insert(create_request.form_fields, g_strdup("title"), g_strdup("China 1897"));
  g_hash_table_insert(create_request.form_fields, g_strdup("description"), g_strdup("First public collection"));
  g_hash_table_insert(create_request.form_fields, g_strdup("is_public"), g_strdup("1"));
  g_assert_true(philatelist_http_dispatch_request(&config, &create_request, &create_response));
  g_assert_cmpuint(create_response.status_code, ==, 303);
  g_assert_cmpstr(g_hash_table_lookup(create_response.headers, "Location"), ==, "/admin");

  init_request(&create_stamp_request, "POST", "/admin/stamps");
  g_hash_table_insert(create_stamp_request.cookies,
                      g_strdup("philatelist_session"),
                      g_strdup(session_cookie));
  g_hash_table_insert(create_stamp_request.form_fields,
                      g_strdup("csrf_token"),
                      g_strdup(csrf_token));
  g_hash_table_insert(create_stamp_request.form_fields, g_strdup("collection_slug"), g_strdup("china-1897"));
  g_hash_table_insert(create_stamp_request.form_fields, g_strdup("title"), g_strdup("Red Revenue"));
  g_hash_table_insert(create_stamp_request.form_fields, g_strdup("description"), g_strdup("Classic overprint issue"));
  request_add_file(&create_stamp_request, "image",
                   philatelist_http_upload_new("red-revenue.jpg",
                                               "image/jpeg",
                                               (const guint8 *) "\xff\xd8\xff\xe0\x00\x10JFIF\x00\x01\x02\x00\x00\x01",
                                               16));
  g_assert_true(philatelist_http_dispatch_request(&config, &create_stamp_request, &create_stamp_response));
  g_assert_cmpuint(create_stamp_response.status_code, ==, 303);
  g_assert_cmpstr(g_hash_table_lookup(create_stamp_response.headers, "Location"), ==, "/collections/china-1897");

  init_request(&create_tag_request, "POST", "/admin/stamps/1/tags");
  g_hash_table_insert(create_tag_request.cookies,
                      g_strdup("philatelist_session"),
                      g_strdup(session_cookie));
  g_hash_table_insert(create_tag_request.form_fields,
                      g_strdup("csrf_token"),
                      g_strdup(csrf_token));
  g_hash_table_insert(create_tag_request.form_fields, g_strdup("category"), g_strdup("region"));
  g_hash_table_insert(create_tag_request.form_fields, g_strdup("value"), g_strdup("china"));
  g_assert_true(philatelist_http_dispatch_request(&config, &create_tag_request, &create_tag_response));
  g_assert_cmpuint(create_tag_response.status_code, ==, 303);
  g_assert_cmpstr(g_hash_table_lookup(create_tag_response.headers, "Location"), ==, "/stamps/1");

  init_request(&list_request, "GET", "/collections");
  g_assert_true(philatelist_http_dispatch_request(&config, &list_request, &list_response));
  g_assert_cmpuint(list_response.status_code, ==, 200);
  g_assert_nonnull(g_strstr_len(list_response.body, -1, "China 1897"));

  init_request(&detail_request, "GET", "/collections/china-1897");
  g_assert_true(philatelist_http_dispatch_request(&config, &detail_request, &detail_response));
  g_assert_cmpuint(detail_response.status_code, ==, 200);
  g_assert_nonnull(g_strstr_len(detail_response.body, -1, "First public collection"));
  g_assert_nonnull(g_strstr_len(detail_response.body, -1, "Red Revenue"));

  init_request(&stamp_detail_request, "GET", "/stamps/1");
  g_assert_true(philatelist_http_dispatch_request(&config, &stamp_detail_request, &stamp_detail_response));
  g_assert_cmpuint(stamp_detail_response.status_code, ==, 200);
  g_assert_nonnull(g_strstr_len(stamp_detail_response.body, -1, "Classic overprint issue"));
  g_assert_nonnull(g_strstr_len(stamp_detail_response.body, -1, "images/"));

  init_request(&tag_detail_request, "GET", "/tags/region/china");
  g_assert_true(philatelist_http_dispatch_request(&config, &tag_detail_request, &tag_detail_response));
  g_assert_cmpuint(tag_detail_response.status_code, ==, 200);
  g_assert_nonnull(g_strstr_len(tag_detail_response.body, -1, "Red Revenue"));

  clear_request(&login_request);
  clear_request(&create_request);
  clear_request(&create_stamp_request);
  clear_request(&create_tag_request);
  clear_request(&list_request);
  clear_request(&detail_request);
  clear_request(&stamp_detail_request);
  clear_request(&tag_detail_request);
  philatelist_http_response_clear(&login_response);
  philatelist_http_response_clear(&create_response);
  philatelist_http_response_clear(&create_stamp_response);
  philatelist_http_response_clear(&create_tag_response);
  philatelist_http_response_clear(&list_response);
  philatelist_http_response_clear(&detail_response);
  philatelist_http_response_clear(&stamp_detail_response);
  philatelist_http_response_clear(&tag_detail_response);
  g_free(session_token);
  g_free(csrf_token);
  g_free(session_cookie);
  g_free(cookie_value);
  clear_inline_config(&config);
  g_assert_cmpint(g_remove(db_path), ==, 0);
  g_free(db_path);
  g_free(migration_dir);
}

static void
test_returns_not_found_for_unknown_paths(void)
{
  PhilatelistHttpRequest request = { 0 };
  PhilatelistHttpResponse response = { 0 };

  init_request(&request, "GET", "/nope");
  g_assert_true(philatelist_http_dispatch_request(NULL, &request, &response));
  g_assert_cmpuint(response.status_code, ==, 404);

  clear_request(&request);
  philatelist_http_response_clear(&response);
}

static void
test_starts_with_configured_http_bind_address(void)
{
  PhilatelistConfig config = { 0 };
  PhilatelistHttpServer *server = NULL;
  GError *error = NULL;
  guint port = 0;

  port = find_ephemeral_port();
  if (port == 0) {
    g_test_skip("Ephemeral bind not permitted in current environment");
    g_clear_error(&error);
    return;
  }

  init_http_bind_config(&config, "127.0.0.1", port);
  server = philatelist_http_server_start(&config, &error);
  if (!server && error != NULL &&
      g_str_has_prefix(error->message, "Operation not permitted")) {
    g_test_skip("Cannot bind sockets in current environment");
    clear_http_bind_config(&config);
    g_clear_error(&error);
    return;
  }
  g_assert_nonnull(server);
  g_assert_no_error(error);
  philatelist_http_server_stop(server);

  clear_http_bind_config(&config);
  g_clear_error(&error);
}

static void
test_rejects_invalid_http_bind_address(void)
{
  PhilatelistConfig config = { 0 };
  PhilatelistHttpServer *server = NULL;
  GError *error = NULL;

  init_http_bind_config(&config, "256.0.0.1", 18080);
  server = philatelist_http_server_start(&config, &error);
  g_assert_null(server);
  g_assert_error(error,
                 g_quark_from_static_string("philatelist-http-server-error"),
                 1);
  g_clear_error(&error);
  clear_http_bind_config(&config);
}

static void
test_search_returns_public_matches(void)
{
  gchar *db_path = g_build_filename(g_get_tmp_dir(), "philatelist-http-search.db", NULL);
  gchar *migration_dir = project_migrations_dir();
  PhilatelistConfig config;
  PhilatelistHttpRequest request = { 0 };
  PhilatelistHttpResponse response = { 0 };
  gint64 collection_id = 0;
  gint64 stamp_id = 0;
  GError *error = NULL;

  g_remove(db_path);
  init_sqlite_config(&config, db_path, migration_dir);
  g_assert_true(philatelist_migrate_apply_pending(&config, NULL, &error));
  g_assert_no_error(error);
  g_assert_true(philatelist_collection_create(&config,
                                              "china-1897",
                                              "China 1897",
                                              "Public collection",
                                              TRUE,
                                              &collection_id,
                                              &error));
  g_assert_no_error(error);
  g_assert_true(philatelist_stamp_create(&config,
                                         collection_id,
                                         "Red Revenue",
                                         "Classic overprint issue",
                                         "",
                                         &stamp_id,
                                         &error));
  g_assert_no_error(error);
  g_assert_true(philatelist_tag_attach_to_stamp(&config, stamp_id, "region", "china", NULL, &error));
  g_assert_no_error(error);

  init_request(&request, "GET", "/search");
  g_hash_table_insert(request.query_params, g_strdup("q"), g_strdup("china"));
  g_assert_true(philatelist_http_dispatch_request(&config, &request, &response));
  g_assert_cmpuint(response.status_code, ==, 200);
  g_assert_nonnull(g_strstr_len(response.body, -1, "China 1897"));
  g_assert_nonnull(g_strstr_len(response.body, -1, "Red Revenue"));

  clear_request(&request);
  philatelist_http_response_clear(&response);
  clear_inline_config(&config);
  g_assert_cmpint(g_remove(db_path), ==, 0);
  g_free(db_path);
  g_free(migration_dir);
}

static void
test_media_serves_public_image_and_blocks_private(void)
{
  static const guint8 png_bytes[] = {
    0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a,
    0x00, 0x00, 0x00, 0x0d, 0x49, 0x48, 0x44, 0x52
  };
  gchar *db_path = g_build_filename(g_get_tmp_dir(), "philatelist-http-media.db", NULL);
  gchar *migration_dir = project_migrations_dir();
  PhilatelistConfig config;
  gint64 public_cid = 0;
  gint64 private_cid = 0;
  gchar *public_relpath = NULL;
  gchar *private_relpath = NULL;
  gchar *public_media_path = NULL;
  gchar *private_media_path = NULL;
  gchar *public_abs = NULL;
  gchar *private_abs = NULL;
  PhilatelistHttpRequest pub_request = { 0 };
  PhilatelistHttpRequest priv_request = { 0 };
  PhilatelistHttpResponse pub_response = { 0 };
  PhilatelistHttpResponse priv_response = { 0 };
  GError *error = NULL;

  g_remove(db_path);
  init_sqlite_config(&config, db_path, migration_dir);
  g_assert_true(philatelist_migrate_apply_pending(&config, NULL, &error));
  g_assert_no_error(error);
  g_assert_true(philatelist_collection_create(&config, "public-album", "Public Album",
                                              "", TRUE, &public_cid, &error));
  g_assert_no_error(error);
  g_assert_true(philatelist_collection_create(&config, "private-album", "Private Album",
                                              "", FALSE, &private_cid, &error));
  g_assert_no_error(error);

  g_assert_true(philatelist_storage_store_image(&config, "pub.png", png_bytes,
                                                sizeof(png_bytes), &public_relpath, &error));
  g_assert_no_error(error);
  g_assert_true(philatelist_storage_store_image(&config, "priv.png", png_bytes,
                                                sizeof(png_bytes), &private_relpath, &error));
  g_assert_no_error(error);
  g_assert_true(philatelist_stamp_create(&config, public_cid, "Pub Stamp",
                                         "", public_relpath, NULL, &error));
  g_assert_no_error(error);
  g_assert_true(philatelist_stamp_create(&config, private_cid, "Priv Stamp",
                                         "", private_relpath, NULL, &error));
  g_assert_no_error(error);

  public_media_path = g_strconcat("/media/", public_relpath, NULL);
  init_request(&pub_request, "GET", public_media_path);
  g_assert_true(philatelist_http_dispatch_request(&config, &pub_request, &pub_response));
  g_assert_cmpuint(pub_response.status_code, ==, 200);
  g_assert_cmpuint(pub_response.body_length, ==, sizeof(png_bytes));
  g_assert_cmpint(memcmp(pub_response.body, png_bytes, sizeof(png_bytes)), ==, 0);
  g_assert_cmpstr(pub_response.content_type, ==, "image/png");
  g_assert_nonnull(pub_response.headers);
  g_assert_nonnull(g_hash_table_lookup(pub_response.headers, "ETag"));

  private_media_path = g_strconcat("/media/", private_relpath, NULL);
  init_request(&priv_request, "GET", private_media_path);
  g_assert_true(philatelist_http_dispatch_request(&config, &priv_request, &priv_response));
  g_assert_cmpuint(priv_response.status_code, ==, 404);

  public_abs = philatelist_storage_absolute_path(&config, public_relpath);
  private_abs = philatelist_storage_absolute_path(&config, private_relpath);
  g_remove(public_abs);
  g_remove(private_abs);
  {
    gchar *month = g_path_get_dirname(public_abs);
    gchar *year = g_path_get_dirname(month);
    gchar *images = g_path_get_dirname(year);
    g_rmdir(month);
    g_rmdir(year);
    g_rmdir(images);
    g_rmdir(config.storage_root_dir);
    g_free(month);
    g_free(year);
    g_free(images);
  }

  clear_request(&pub_request);
  clear_request(&priv_request);
  philatelist_http_response_clear(&pub_response);
  philatelist_http_response_clear(&priv_response);
  g_free(public_abs);
  g_free(private_abs);
  g_free(public_relpath);
  g_free(private_relpath);
  g_free(public_media_path);
  g_free(private_media_path);
  clear_inline_config(&config);
  g_remove(db_path);
  g_free(db_path);
  g_free(migration_dir);
}

static void
test_media_serves_private_image_to_authenticated_admin(void)
{
  static const guint8 png_bytes[] = {
    0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a,
    0x00, 0x00, 0x00, 0x0d, 0x49, 0x48, 0x44, 0x52
  };
  gchar *db_path = g_build_filename(g_get_tmp_dir(), "philatelist-http-media-admin.db", NULL);
  gchar *migration_dir = project_migrations_dir();
  PhilatelistConfig config;
  gint64 private_cid = 0;
  gchar *relpath = NULL;
  gchar *media_path = NULL;
  gchar *abs = NULL;
  gchar *cookie_value = NULL;
  gchar *session_token = NULL;
  gchar *csrf_token = NULL;
  gchar *session_cookie = NULL;
  PhilatelistHttpRequest login_request = { 0 };
  PhilatelistHttpRequest media_request = { 0 };
  PhilatelistHttpRequest anon_request = { 0 };
  PhilatelistHttpResponse login_response = { 0 };
  PhilatelistHttpResponse media_response = { 0 };
  PhilatelistHttpResponse anon_response = { 0 };
  GError *error = NULL;

  g_remove(db_path);
  init_sqlite_config(&config, db_path, migration_dir);
  g_assert_true(philatelist_migrate_apply_pending(&config, NULL, &error));
  g_assert_no_error(error);
  g_assert_true(philatelist_auth_create_admin(&config, "admin", "password123", &error));
  g_assert_no_error(error);
  g_assert_true(philatelist_collection_create(&config, "private-album", "Private Album",
                                              "", FALSE, &private_cid, &error));
  g_assert_no_error(error);
  g_assert_true(philatelist_storage_store_image(&config, "s.png", png_bytes,
                                                sizeof(png_bytes), &relpath, &error));
  g_assert_no_error(error);
  g_assert_true(philatelist_stamp_create(&config, private_cid, "Priv Stamp",
                                         "", relpath, NULL, &error));
  g_assert_no_error(error);

  init_request(&login_request, "POST", "/admin/login");
  g_hash_table_insert(login_request.form_fields, g_strdup("username"), g_strdup("admin"));
  g_hash_table_insert(login_request.form_fields, g_strdup("password"), g_strdup("password123"));
  g_assert_true(philatelist_http_dispatch_request(&config, &login_request, &login_response));
  cookie_value = g_strdup(g_hash_table_lookup(login_response.headers, "Set-Cookie"));
  g_assert_nonnull(cookie_value);
  split_session_cookie(cookie_value, &session_token, &csrf_token, &session_cookie);

  media_path = g_strconcat("/media/", relpath, NULL);

  init_request(&media_request, "GET", media_path);
  g_hash_table_insert(media_request.cookies, g_strdup("philatelist_session"), g_strdup(session_cookie));
  g_assert_true(philatelist_http_dispatch_request(&config, &media_request, &media_response));
  g_assert_cmpuint(media_response.status_code, ==, 200);
  g_assert_cmpuint(media_response.body_length, ==, sizeof(png_bytes));

  init_request(&anon_request, "GET", media_path);
  g_assert_true(philatelist_http_dispatch_request(&config, &anon_request, &anon_response));
  g_assert_cmpuint(anon_response.status_code, ==, 404);

  abs = philatelist_storage_absolute_path(&config, relpath);
  g_remove(abs);
  {
    gchar *month = g_path_get_dirname(abs);
    gchar *year = g_path_get_dirname(month);
    gchar *images = g_path_get_dirname(year);
    g_rmdir(month);
    g_rmdir(year);
    g_rmdir(images);
    g_rmdir(config.storage_root_dir);
    g_free(month);
    g_free(year);
    g_free(images);
  }

  clear_request(&login_request);
  clear_request(&media_request);
  clear_request(&anon_request);
  philatelist_http_response_clear(&login_response);
  philatelist_http_response_clear(&media_response);
  philatelist_http_response_clear(&anon_response);
  g_free(abs);
  g_free(relpath);
  g_free(media_path);
  g_free(cookie_value);
  g_free(session_token);
  g_free(csrf_token);
  g_free(session_cookie);
  clear_inline_config(&config);
  g_remove(db_path);
  g_free(db_path);
  g_free(migration_dir);
}

static void
test_stamp_comment_submission_and_honeypot(void)
{
  gchar *db_path = g_build_filename(g_get_tmp_dir(), "philatelist-http-comment.db", NULL);
  gchar *migration_dir = project_migrations_dir();
  PhilatelistConfig config;
  gint64 collection_id = 0;
  gint64 stamp_id = 0;
  gchar *path = NULL;
  PhilatelistHttpRequest human_request = { 0 };
  PhilatelistHttpRequest bot_request = { 0 };
  PhilatelistHttpResponse human_response = { 0 };
  PhilatelistHttpResponse bot_response = { 0 };
  GPtrArray *moderation = NULL;
  GError *error = NULL;

  g_remove(db_path);
  init_sqlite_config(&config, db_path, migration_dir);
  g_assert_true(philatelist_migrate_apply_pending(&config, NULL, &error));
  g_assert_no_error(error);
  g_assert_true(philatelist_collection_create(&config, "china-1897", "China 1897",
                                              "", TRUE, &collection_id, &error));
  g_assert_no_error(error);
  g_assert_true(philatelist_stamp_create(&config, collection_id, "Red Revenue",
                                         "", "", &stamp_id, &error));
  g_assert_no_error(error);

  path = g_strdup_printf("/stamps/%" G_GINT64_FORMAT "/comments", stamp_id);

  /* Human submission: honeypot field empty -> a pending comment is created. */
  init_request(&human_request, "POST", path);
  g_hash_table_insert(human_request.form_fields, g_strdup("author_name"), g_strdup("Carol"));
  g_hash_table_insert(human_request.form_fields, g_strdup("body"), g_strdup("Beautiful stamp!"));
  g_hash_table_insert(human_request.form_fields, g_strdup("website"), g_strdup(""));
  g_assert_true(philatelist_http_dispatch_request(&config, &human_request, &human_response));
  g_assert_cmpuint(human_response.status_code, ==, 303);

  moderation = philatelist_comment_list_for_moderation(&config, &error);
  g_assert_no_error(error);
  g_assert_cmpuint(moderation->len, ==, 1);
  g_ptr_array_unref(moderation);

  /* Bot submission: honeypot field filled -> silently discarded, no comment. */
  init_request(&bot_request, "POST", path);
  g_hash_table_insert(bot_request.form_fields, g_strdup("author_name"), g_strdup("SpamBot"));
  g_hash_table_insert(bot_request.form_fields, g_strdup("body"), g_strdup("Buy cheap stamps now"));
  g_hash_table_insert(bot_request.form_fields, g_strdup("website"), g_strdup("http://spam.example"));
  g_assert_true(philatelist_http_dispatch_request(&config, &bot_request, &bot_response));

  moderation = philatelist_comment_list_for_moderation(&config, &error);
  g_assert_no_error(error);
  g_assert_cmpuint(moderation->len, ==, 1);
  g_ptr_array_unref(moderation);

  clear_request(&human_request);
  clear_request(&bot_request);
  philatelist_http_response_clear(&human_response);
  philatelist_http_response_clear(&bot_response);
  clear_inline_config(&config);
  g_assert_cmpint(g_remove(db_path), ==, 0);
  g_free(path);
  g_free(db_path);
  g_free(migration_dir);
}

static void
test_admin_comment_moderation_queue_and_approve(void)
{
  gchar *db_path = g_build_filename(g_get_tmp_dir(), "philatelist-http-admin-comment.db", NULL);
  gchar *migration_dir = project_migrations_dir();
  PhilatelistConfig config;
  gint64 collection_id = 0;
  gint64 stamp_id = 0;
  gint64 comment_id = 0;
  gchar *moderate_path = NULL;
  gchar *cookie_value = NULL;
  gchar *session_token = NULL;
  gchar *csrf_token = NULL;
  gchar *session_cookie = NULL;
  PhilatelistHttpRequest login_request = { 0 };
  PhilatelistHttpRequest queue_request = { 0 };
  PhilatelistHttpRequest moderate_request = { 0 };
  PhilatelistHttpResponse login_response = { 0 };
  PhilatelistHttpResponse queue_response = { 0 };
  PhilatelistHttpResponse moderate_response = { 0 };
  GPtrArray *approved = NULL;
  GError *error = NULL;

  g_remove(db_path);
  init_sqlite_config(&config, db_path, migration_dir);
  g_assert_true(philatelist_migrate_apply_pending(&config, NULL, &error));
  g_assert_no_error(error);
  g_assert_true(philatelist_auth_create_admin(&config, "admin", "password123", &error));
  g_assert_no_error(error);
  g_assert_true(philatelist_collection_create(&config, "china-1897", "China 1897",
                                              "", TRUE, &collection_id, &error));
  g_assert_no_error(error);
  g_assert_true(philatelist_stamp_create(&config, collection_id, "Red Revenue",
                                         "", "", &stamp_id, &error));
  g_assert_no_error(error);
  g_assert_true(philatelist_comment_create(&config, stamp_id, "Alice", "", "Pending comment",
                                           "", &comment_id, &error));
  g_assert_no_error(error);

  init_request(&login_request, "POST", "/admin/login");
  g_hash_table_insert(login_request.form_fields, g_strdup("username"), g_strdup("admin"));
  g_hash_table_insert(login_request.form_fields, g_strdup("password"), g_strdup("password123"));
  g_assert_true(philatelist_http_dispatch_request(&config, &login_request, &login_response));
  cookie_value = g_strdup(g_hash_table_lookup(login_response.headers, "Set-Cookie"));
  g_assert_nonnull(cookie_value);
  split_session_cookie(cookie_value, &session_token, &csrf_token, &session_cookie);

  init_request(&queue_request, "GET", "/admin/comments");
  g_hash_table_insert(queue_request.cookies, g_strdup("philatelist_session"), g_strdup(session_cookie));
  g_assert_true(philatelist_http_dispatch_request(&config, &queue_request, &queue_response));
  g_assert_cmpuint(queue_response.status_code, ==, 200);
  g_assert_nonnull(g_strstr_len(queue_response.body, -1, "Alice"));
  g_assert_nonnull(g_strstr_len(queue_response.body, -1, "Pending comment"));

  moderate_path = g_strdup_printf("/admin/comments/%" G_GINT64_FORMAT "/moderate", comment_id);
  init_request(&moderate_request, "POST", moderate_path);
  g_hash_table_insert(moderate_request.cookies, g_strdup("philatelist_session"), g_strdup(session_cookie));
  g_hash_table_insert(moderate_request.form_fields, g_strdup("csrf_token"), g_strdup(csrf_token));
  g_hash_table_insert(moderate_request.form_fields, g_strdup("action"), g_strdup("approve"));
  g_assert_true(philatelist_http_dispatch_request(&config, &moderate_request, &moderate_response));
  g_assert_cmpuint(moderate_response.status_code, ==, 303);

  approved = philatelist_comment_list_approved(&config, stamp_id, &error);
  g_assert_no_error(error);
  g_assert_cmpuint(approved->len, ==, 1);
  g_ptr_array_unref(approved);

  clear_request(&login_request);
  clear_request(&queue_request);
  clear_request(&moderate_request);
  philatelist_http_response_clear(&login_response);
  philatelist_http_response_clear(&queue_response);
  philatelist_http_response_clear(&moderate_response);
  g_free(cookie_value);
  g_free(session_token);
  g_free(csrf_token);
  g_free(session_cookie);
  g_free(moderate_path);
  clear_inline_config(&config);
  g_assert_cmpint(g_remove(db_path), ==, 0);
  g_free(db_path);
  g_free(migration_dir);
}

static void
test_stamp_comment_post_is_rate_limited_per_ip(void)
{
  gchar *db_path = g_build_filename(g_get_tmp_dir(), "philatelist-http-comment-rl.db", NULL);
  gchar *migration_dir = project_migrations_dir();
  PhilatelistConfig config;
  gint64 collection_id = 0;
  gint64 stamp_id = 0;
  gchar *comment_path = NULL;
  guint accepted = 0;
  guint limited = 0;
  GError *error = NULL;

  g_remove(db_path);
  init_sqlite_config(&config, db_path, migration_dir);
  g_assert_true(philatelist_migrate_apply_pending(&config, NULL, &error));
  g_assert_no_error(error);
  g_assert_true(philatelist_collection_create(&config, "rl-album", "RL Album",
                                              "public", TRUE, &collection_id, &error));
  g_assert_no_error(error);
  g_assert_true(philatelist_stamp_create(&config, collection_id, "RL Stamp",
                                         "desc", "", &stamp_id, &error));
  g_assert_no_error(error);

  comment_path = g_strdup_printf("/stamps/%" G_GINT64_FORMAT "/comments", stamp_id);

  /* 同一 IP 连发评论：容量内放行（303），超出后被限（429）。单测内连续调用耗时
   * 远小于令牌补充窗口，故耗尽容量后必然触限。 */
  for (guint i = 0; i < 6; i++) {
    PhilatelistHttpRequest request = { 0 };
    PhilatelistHttpResponse response = { 0 };

    init_request(&request, "POST", comment_path);
    request.client_ip = "203.0.113.7";
    g_hash_table_insert(request.form_fields, g_strdup("author_name"), g_strdup("访客"));
    g_hash_table_insert(request.form_fields, g_strdup("body"), g_strdup("很棒的邮票"));
    g_assert_true(philatelist_http_dispatch_request(&config, &request, &response));
    if (response.status_code == 303) {
      accepted++;
    } else if (response.status_code == 429) {
      limited++;
    }
    clear_request(&request);
    philatelist_http_response_clear(&response);
  }

  g_assert_cmpuint(accepted, ==, 5);
  g_assert_cmpuint(limited, ==, 1);

  clear_inline_config(&config);
  g_assert_cmpint(g_remove(db_path), ==, 0);
  g_free(comment_path);
  g_free(db_path);
  g_free(migration_dir);
}

/* 构造一张带手工 EXIF（Make=Canon, Model=M1）的有效 JPEG，用于上传提取测试；
 * 与 test_exif.c 同法：MagickWand 生成有效 JPEG，再在 SOI 后注入 EXIF APP1 段。 */
static const guint8 HTTP_EXIF_APP1[] = {
  0xFF, 0xE1, 0x00, 0x34,
  'E', 'x', 'i', 'f', 0x00, 0x00,
  0x49, 0x49, 0x2A, 0x00, 0x08, 0x00, 0x00, 0x00,
  0x02, 0x00,
  0x0F, 0x01, 0x02, 0x00, 0x06, 0x00, 0x00, 0x00, 0x26, 0x00, 0x00, 0x00,
  0x10, 0x01, 0x02, 0x00, 0x03, 0x00, 0x00, 0x00, 'M', '1', 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00,
  'C', 'a', 'n', 'o', 'n', 0x00
};

static GByteArray *
jpeg_with_exif_bytes(void)
{
  MagickWand *wand = NULL;
  PixelWand *background = NULL;
  unsigned char *blob = NULL;
  size_t blob_len = 0;
  GByteArray *out = g_byte_array_new();

  philatelist_thumbnail_init(NULL);
  wand = NewMagickWand();
  background = NewPixelWand();
  PixelSetColor(background, "red");
  MagickNewImage(wand, 16, 16, background);
  MagickSetImageFormat(wand, "JPEG");
  blob = MagickGetImageBlob(wand, &blob_len);

  g_byte_array_append(out, blob, 2);
  g_byte_array_append(out, HTTP_EXIF_APP1, sizeof(HTTP_EXIF_APP1));
  g_byte_array_append(out, blob + 2, (guint) (blob_len - 2));

  MagickRelinquishMemory(blob);
  DestroyPixelWand(background);
  DestroyMagickWand(wand);
  return out;
}

static void
test_admin_stamp_upload_extracts_exif(void)
{
  gchar *db_path = g_build_filename(g_get_tmp_dir(), "philatelist-http-exif-upload.db", NULL);
  gchar *migration_dir = project_migrations_dir();
  PhilatelistConfig config;
  PhilatelistHttpRequest login_request = { 0 };
  PhilatelistHttpRequest create_stamp_request = { 0 };
  PhilatelistHttpResponse login_response = { 0 };
  PhilatelistHttpResponse create_stamp_response = { 0 };
  PhilatelistStamp *stamp = NULL;
  GByteArray *jpeg = NULL;
  gchar *cookie_value = NULL;
  gchar *session_token = NULL;
  gchar *csrf_token = NULL;
  gchar *session_cookie = NULL;
  gint64 collection_id = 0;
  GError *error = NULL;

  g_remove(db_path);
  init_sqlite_config(&config, db_path, migration_dir);
  g_assert_true(philatelist_migrate_apply_pending(&config, NULL, &error));
  g_assert_no_error(error);
  g_assert_true(philatelist_auth_create_admin(&config, "admin", "password123", &error));
  g_assert_no_error(error);
  g_assert_true(philatelist_collection_create(&config, "china-1897", "China 1897",
                                              "", TRUE, &collection_id, &error));
  g_assert_no_error(error);

  init_request(&login_request, "POST", "/admin/login");
  g_hash_table_insert(login_request.form_fields, g_strdup("username"), g_strdup("admin"));
  g_hash_table_insert(login_request.form_fields, g_strdup("password"), g_strdup("password123"));
  g_assert_true(philatelist_http_dispatch_request(&config, &login_request, &login_response));
  cookie_value = g_strdup(g_hash_table_lookup(login_response.headers, "Set-Cookie"));
  g_assert_nonnull(cookie_value);
  split_session_cookie(cookie_value, &session_token, &csrf_token, &session_cookie);

  jpeg = jpeg_with_exif_bytes();
  init_request(&create_stamp_request, "POST", "/admin/stamps");
  g_hash_table_insert(create_stamp_request.cookies, g_strdup("philatelist_session"), g_strdup(session_cookie));
  g_hash_table_insert(create_stamp_request.form_fields, g_strdup("csrf_token"), g_strdup(csrf_token));
  g_hash_table_insert(create_stamp_request.form_fields, g_strdup("collection_slug"), g_strdup("china-1897"));
  g_hash_table_insert(create_stamp_request.form_fields, g_strdup("title"), g_strdup("Red Revenue"));
  request_add_file(&create_stamp_request, "image",
                   philatelist_http_upload_new("photo.jpg", "image/jpeg", jpeg->data, jpeg->len));
  g_assert_true(philatelist_http_dispatch_request(&config, &create_stamp_request, &create_stamp_response));
  g_assert_cmpuint(create_stamp_response.status_code, ==, 303);

  /* 上传应已自动提取并存储 EXIF（首个邮票 id=1）。 */
  g_assert_true(philatelist_stamp_get_by_id(&config, 1, &stamp, &error));
  g_assert_no_error(error);
  g_assert_nonnull(stamp);
  g_assert_cmpstr(stamp->exif_camera_make, ==, "Canon");
  g_assert_cmpstr(stamp->exif_camera_model, ==, "M1");

  philatelist_stamp_free(stamp);
  g_byte_array_unref(jpeg);
  clear_request(&login_request);
  clear_request(&create_stamp_request);
  philatelist_http_response_clear(&login_response);
  philatelist_http_response_clear(&create_stamp_response);
  g_free(cookie_value);
  g_free(session_token);
  g_free(csrf_token);
  g_free(session_cookie);
  clear_inline_config(&config);
  g_assert_cmpint(g_remove(db_path), ==, 0);
  g_free(db_path);
  g_free(migration_dir);
}

static void
test_media_conditional_request_returns_304(void)
{
  static const guint8 png_bytes[] = {
    0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a,
    0x00, 0x00, 0x00, 0x0d, 0x49, 0x48, 0x44, 0x52
  };
  gchar *db_path = g_build_filename(g_get_tmp_dir(), "philatelist-http-media-304.db", NULL);
  gchar *migration_dir = project_migrations_dir();
  PhilatelistConfig config;
  gint64 public_cid = 0;
  gchar *relpath = NULL;
  gchar *media_path = NULL;
  gchar *abs = NULL;
  gchar *etag = NULL;
  PhilatelistHttpRequest first = { 0 };
  PhilatelistHttpRequest second = { 0 };
  PhilatelistHttpResponse first_resp = { 0 };
  PhilatelistHttpResponse second_resp = { 0 };
  GError *error = NULL;

  g_remove(db_path);
  init_sqlite_config(&config, db_path, migration_dir);
  g_assert_true(philatelist_migrate_apply_pending(&config, NULL, &error));
  g_assert_no_error(error);
  g_assert_true(philatelist_collection_create(&config, "public-album", "Public Album",
                                              "", TRUE, &public_cid, &error));
  g_assert_no_error(error);
  g_assert_true(philatelist_storage_store_image(&config, "p.png", png_bytes,
                                                sizeof(png_bytes), &relpath, &error));
  g_assert_no_error(error);
  g_assert_true(philatelist_stamp_create(&config, public_cid, "Pub Stamp", "",
                                         relpath, NULL, &error));
  g_assert_no_error(error);

  media_path = g_strconcat("/media/", relpath, NULL);

  /* 首次请求：200 + 内容派生 ETag。 */
  init_request(&first, "GET", media_path);
  g_assert_true(philatelist_http_dispatch_request(&config, &first, &first_resp));
  g_assert_cmpuint(first_resp.status_code, ==, 200);
  etag = g_strdup(g_hash_table_lookup(first_resp.headers, "ETag"));
  g_assert_nonnull(etag);

  /* 二次请求：If-None-Match 命中 → 304 且无响应体，仍回带 ETag。 */
  init_request(&second, "GET", media_path);
  second.if_none_match = etag;
  g_assert_true(philatelist_http_dispatch_request(&config, &second, &second_resp));
  g_assert_cmpuint(second_resp.status_code, ==, 304);
  g_assert_cmpuint(second_resp.body_length, ==, 0);
  g_assert_cmpstr(g_hash_table_lookup(second_resp.headers, "ETag"), ==, etag);

  abs = philatelist_storage_absolute_path(&config, relpath);
  g_remove(abs);
  {
    gchar *month = g_path_get_dirname(abs);
    gchar *year = g_path_get_dirname(month);
    gchar *images = g_path_get_dirname(year);
    g_rmdir(month); g_rmdir(year); g_rmdir(images);
    g_rmdir(config.storage_root_dir);
    g_free(month); g_free(year); g_free(images);
  }

  clear_request(&first);
  clear_request(&second);
  philatelist_http_response_clear(&first_resp);
  philatelist_http_response_clear(&second_resp);
  g_free(etag);
  g_free(abs);
  g_free(relpath);
  g_free(media_path);
  clear_inline_config(&config);
  g_remove(db_path);
  g_free(db_path);
  g_free(migration_dir);
}

static void
test_stamp_detail_page_honors_accept_language(void)
{
  gchar *db_path = g_build_filename(g_get_tmp_dir(), "philatelist-http-i18n.db", NULL);
  gchar *migration_dir = project_migrations_dir();
  gchar *locale_dir = g_dir_make_tmp("philatelist-http-locale-XXXXXX", NULL);
  gchar *zh = g_build_filename(locale_dir, "zh.ini", NULL);
  gchar *en = g_build_filename(locale_dir, "en.ini", NULL);
  PhilatelistConfig config;
  PhilatelistI18n *i18n = NULL;
  gint64 cid = 0;
  gint64 sid = 0;
  gchar *path = NULL;
  PhilatelistHttpRequest request = { 0 };
  PhilatelistHttpResponse response = { 0 };
  GError *error = NULL;

  g_file_set_contents(zh, "[messages]\nnav.back_to_collection=返回收藏\ncomment.section=评论\n", -1, NULL);
  g_file_set_contents(en, "[messages]\nnav.back_to_collection=Back to collection\ncomment.section=Comments\n", -1, NULL);
  i18n = philatelist_i18n_new(locale_dir, "zh", NULL);
  g_assert_nonnull(i18n);
  philatelist_render_set_i18n(i18n);

  g_remove(db_path);
  init_sqlite_config(&config, db_path, migration_dir);
  g_assert_true(philatelist_migrate_apply_pending(&config, NULL, &error));
  g_assert_no_error(error);
  g_assert_true(philatelist_collection_create(&config, "china-1897", "China 1897", "", TRUE, &cid, &error));
  g_assert_no_error(error);
  g_assert_true(philatelist_stamp_create(&config, cid, "Red Revenue", "", "", &sid, &error));
  g_assert_no_error(error);

  /* Accept-Language: en → 经 dispatch 协商后页面 UI 应为英文。 */
  path = g_strdup_printf("/stamps/%" G_GINT64_FORMAT, sid);
  init_request(&request, "GET", path);
  request.accept_language = "en-US,en;q=0.9,zh;q=0.8";
  g_assert_true(philatelist_http_dispatch_request(&config, &request, &response));
  g_assert_cmpuint(response.status_code, ==, 200);
  g_assert_nonnull(g_strstr_len(response.body, -1, "Back to collection"));

  /* 复位全局注入，避免影响后续用例。 */
  philatelist_render_set_i18n(NULL);
  philatelist_render_set_request_locale(NULL);

  clear_request(&request);
  philatelist_http_response_clear(&response);
  philatelist_i18n_free(i18n);
  clear_inline_config(&config);
  g_remove(db_path);
  g_remove(zh);
  g_remove(en);
  g_rmdir(locale_dir);
  g_free(path);
  g_free(db_path);
  g_free(migration_dir);
  g_free(zh);
  g_free(en);
  g_free(locale_dir);
}

static void
test_responses_carry_security_headers(void)
{
  PhilatelistHttpRequest request = { 0 };
  PhilatelistHttpResponse response = { 0 };
  const gchar *csp = NULL;

  /* 任意路由的响应都应带安全头（此处用公开首页，无需 db）。 */
  init_request(&request, "GET", "/");
  g_assert_true(philatelist_http_dispatch_request(NULL, &request, &response));

  g_assert_nonnull(response.headers);
  csp = g_hash_table_lookup(response.headers, "Content-Security-Policy");
  g_assert_nonnull(csp);
  g_assert_nonnull(g_strstr_len(csp, -1, "script-src 'none'"));
  g_assert_nonnull(g_strstr_len(csp, -1, "frame-ancestors 'none'"));
  g_assert_cmpstr(g_hash_table_lookup(response.headers, "X-Content-Type-Options"), ==, "nosniff");
  g_assert_cmpstr(g_hash_table_lookup(response.headers, "X-Frame-Options"), ==, "DENY");
  g_assert_nonnull(g_hash_table_lookup(response.headers, "Referrer-Policy"));

  clear_request(&request);
  philatelist_http_response_clear(&response);
}

static void
test_media_path_traversal_is_blocked(void)
{
  gchar *db_path = g_build_filename(g_get_tmp_dir(), "philatelist-http-traversal.db", NULL);
  gchar *migration_dir = project_migrations_dir();
  PhilatelistConfig config;
  PhilatelistHttpRequest request = { 0 };
  PhilatelistHttpResponse response = { 0 };
  GError *error = NULL;

  g_remove(db_path);
  init_sqlite_config(&config, db_path, migration_dir);
  g_assert_true(philatelist_migrate_apply_pending(&config, NULL, &error));
  g_assert_no_error(error);

  /* 路径遍历尝试必须 404：既不泄露文件存在性，也绝不读出存储根之外的系统文件。 */
  init_request(&request, "GET", "/media/../../../../etc/passwd");
  g_assert_true(philatelist_http_dispatch_request(&config, &request, &response));
  g_assert_cmpuint(response.status_code, ==, 404);
  if (response.body != NULL) {
    g_assert_null(g_strstr_len(response.body, -1, "root:"));
  }

  clear_request(&request);
  philatelist_http_response_clear(&response);
  clear_inline_config(&config);
  g_remove(db_path);
  g_free(db_path);
  g_free(migration_dir);
}

/* 最小 raw-socket HTTP/1.1 客户端：发起 GET 并读回整段响应（含状态行/头/体）。 */
static gchar *
http_get_raw(guint port, const gchar *path)
{
  int sock = socket(AF_INET, SOCK_STREAM, 0);
  struct sockaddr_in addr;
  struct timeval tv = { .tv_sec = 3, .tv_usec = 0 };
  gchar *request = NULL;
  GString *response = NULL;
  char buf[4096];
  ssize_t n;

  if (sock < 0) {
    return NULL;
  }
  memset(&addr, 0, sizeof(addr));
  addr.sin_family = AF_INET;
  addr.sin_port = htons((guint16) port);
  inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr);
  setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));

  if (connect(sock, (struct sockaddr *) &addr, sizeof(addr)) != 0) {
    close(sock);
    return NULL;
  }
  request = g_strdup_printf("GET %s HTTP/1.1\r\nHost: 127.0.0.1\r\nConnection: close\r\n\r\n", path);
  if (send(sock, request, strlen(request), 0) < 0) {
    g_free(request);
    close(sock);
    return NULL;
  }
  g_free(request);

  response = g_string_new("");
  while ((n = recv(sock, buf, sizeof(buf), 0)) > 0) {
    g_string_append_len(response, buf, (gssize) n);
  }
  close(sock);
  return g_string_free(response, FALSE);
}

static void
test_real_server_serves_homepage_with_security_headers(void)
{
  gchar *db_path = g_build_filename(g_get_tmp_dir(), "philatelist-http-system.db", NULL);
  gchar *migration_dir = project_migrations_dir();
  PhilatelistConfig config;
  PhilatelistHttpServer *server = NULL;
  guint port = 0;
  gchar *response = NULL;
  GError *error = NULL;

  port = find_ephemeral_port();
  if (port == 0) {
    g_test_skip("Ephemeral bind not permitted in current environment");
    g_free(db_path);
    g_free(migration_dir);
    return;
  }

  g_remove(db_path);
  init_sqlite_config(&config, db_path, migration_dir);
  config.http_listen = g_strdup("127.0.0.1");
  config.http_port = port;
  g_assert_true(philatelist_migrate_apply_pending(&config, NULL, &error));
  g_assert_no_error(error);

  server = philatelist_http_server_start(&config, &error);
  if (server == NULL && error != NULL &&
      g_str_has_prefix(error->message, "Operation not permitted")) {
    g_test_skip("Cannot bind sockets in current environment");
    g_clear_error(&error);
    g_free(config.http_listen);
    clear_inline_config(&config);
    g_remove(db_path);
    g_free(db_path);
    g_free(migration_dir);
    return;
  }
  g_assert_nonnull(server);
  g_assert_no_error(error);

  /* 经真实 MHD 路径（handle_http_request：取头/plumbing → dispatch → 安全头 → MHD 响应），
   * 这是 dispatch 单测绕过、唯有真实 HTTP 才能覆盖的一段。 */
  response = http_get_raw(port, "/");
  g_assert_nonnull(response);
  g_assert_nonnull(g_strstr_len(response, -1, "200"));
  g_assert_nonnull(g_strstr_len(response, -1, "Content-Security-Policy"));
  g_assert_nonnull(g_strstr_len(response, -1, "X-Content-Type-Options: nosniff"));

  philatelist_http_server_stop(server);

  g_free(response);
  g_free(config.http_listen);
  clear_inline_config(&config);
  g_remove(db_path);
  g_free(db_path);
  g_free(migration_dir);
}

/* raw-socket 表单 POST（application/x-www-form-urlencoded）。 */
static gchar *
http_post_form(guint port, const gchar *path, const gchar *body)
{
  int sock = socket(AF_INET, SOCK_STREAM, 0);
  struct sockaddr_in addr;
  struct timeval tv = { .tv_sec = 3, .tv_usec = 0 };
  gchar *request = NULL;
  GString *response = NULL;
  char buf[4096];
  ssize_t n;

  if (sock < 0) {
    return NULL;
  }
  memset(&addr, 0, sizeof(addr));
  addr.sin_family = AF_INET;
  addr.sin_port = htons((guint16) port);
  inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr);
  setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));

  if (connect(sock, (struct sockaddr *) &addr, sizeof(addr)) != 0) {
    close(sock);
    return NULL;
  }
  request = g_strdup_printf(
      "POST %s HTTP/1.1\r\nHost: 127.0.0.1\r\n"
      "Content-Type: application/x-www-form-urlencoded\r\n"
      "Content-Length: %zu\r\nConnection: close\r\n\r\n%s",
      path, strlen(body), body);
  if (send(sock, request, strlen(request), 0) < 0) {
    g_free(request);
    close(sock);
    return NULL;
  }
  g_free(request);

  response = g_string_new("");
  while ((n = recv(sock, buf, sizeof(buf), 0)) > 0) {
    g_string_append_len(response, buf, (gssize) n);
  }
  close(sock);
  return g_string_free(response, FALSE);
}

static void
test_real_server_handles_form_post_login(void)
{
  gchar *db_path = g_build_filename(g_get_tmp_dir(), "philatelist-http-postsys.db", NULL);
  gchar *migration_dir = project_migrations_dir();
  PhilatelistConfig config;
  PhilatelistHttpServer *server = NULL;
  guint port = 0;
  gchar *response = NULL;
  GError *error = NULL;

  port = find_ephemeral_port();
  if (port == 0) {
    g_test_skip("Ephemeral bind not permitted in current environment");
    g_free(db_path);
    g_free(migration_dir);
    return;
  }

  g_remove(db_path);
  init_sqlite_config(&config, db_path, migration_dir);
  config.http_listen = g_strdup("127.0.0.1");
  config.http_port = port;
  g_assert_true(philatelist_migrate_apply_pending(&config, NULL, &error));
  g_assert_no_error(error);
  g_assert_true(philatelist_auth_create_admin(&config, "admin", "password123", &error));
  g_assert_no_error(error);

  server = philatelist_http_server_start(&config, &error);
  if (server == NULL && error != NULL &&
      g_str_has_prefix(error->message, "Operation not permitted")) {
    g_test_skip("Cannot bind sockets in current environment");
    g_clear_error(&error);
    g_free(config.http_listen);
    clear_inline_config(&config);
    g_remove(db_path);
    g_free(db_path);
    g_free(migration_dir);
    return;
  }
  g_assert_nonnull(server);
  g_assert_no_error(error);

  /* 真实表单 POST 经 MHD 的 post-processor 解析（dispatch 单测预填 form_fields、绕过此路径）。
   * 登录成功即证明 post-processor + 表单解析 + 会话 cookie 在真实 MHD 下工作。 */
  response = http_post_form(port, "/admin/login", "username=admin&password=password123");
  g_assert_nonnull(response);
  g_assert_nonnull(g_strstr_len(response, -1, "Set-Cookie"));
  g_assert_nonnull(g_strstr_len(response, -1, "philatelist_session"));

  philatelist_http_server_stop(server);

  g_free(response);
  g_free(config.http_listen);
  clear_inline_config(&config);
  g_remove(db_path);
  g_free(db_path);
  g_free(migration_dir);
}

static void
test_admin_can_edit_stamp_exif(void)
{
  gchar *db_path = g_build_filename(g_get_tmp_dir(), "philatelist-http-exif-edit.db", NULL);
  gchar *migration_dir = project_migrations_dir();
  PhilatelistConfig config;
  PhilatelistHttpRequest login_request = { 0 };
  PhilatelistHttpRequest exif_request = { 0 };
  PhilatelistHttpResponse login_response = { 0 };
  PhilatelistHttpResponse exif_response = { 0 };
  PhilatelistStamp *stamp = NULL;
  gchar *cookie_value = NULL;
  gchar *session_token = NULL;
  gchar *csrf_token = NULL;
  gchar *session_cookie = NULL;
  gint64 cid = 0;
  gint64 sid = 0;
  gchar *path = NULL;
  GError *error = NULL;

  g_remove(db_path);
  init_sqlite_config(&config, db_path, migration_dir);
  g_assert_true(philatelist_migrate_apply_pending(&config, NULL, &error));
  g_assert_no_error(error);
  g_assert_true(philatelist_auth_create_admin(&config, "admin", "password123", &error));
  g_assert_no_error(error);
  g_assert_true(philatelist_collection_create(&config, "c", "C", "", TRUE, &cid, &error));
  g_assert_no_error(error);
  g_assert_true(philatelist_stamp_create(&config, cid, "S", "", "", &sid, &error));
  g_assert_no_error(error);

  init_request(&login_request, "POST", "/admin/login");
  g_hash_table_insert(login_request.form_fields, g_strdup("username"), g_strdup("admin"));
  g_hash_table_insert(login_request.form_fields, g_strdup("password"), g_strdup("password123"));
  g_assert_true(philatelist_http_dispatch_request(&config, &login_request, &login_response));
  cookie_value = g_strdup(g_hash_table_lookup(login_response.headers, "Set-Cookie"));
  g_assert_nonnull(cookie_value);
  split_session_cookie(cookie_value, &session_token, &csrf_token, &session_cookie);

  /* 管理员手动覆盖 EXIF（§4.5）。 */
  path = g_strdup_printf("/admin/stamps/%" G_GINT64_FORMAT "/exif", sid);
  init_request(&exif_request, "POST", path);
  g_hash_table_insert(exif_request.cookies, g_strdup("philatelist_session"), g_strdup(session_cookie));
  g_hash_table_insert(exif_request.form_fields, g_strdup("csrf_token"), g_strdup(csrf_token));
  g_hash_table_insert(exif_request.form_fields, g_strdup("exif_camera_make"), g_strdup("Nikon"));
  g_hash_table_insert(exif_request.form_fields, g_strdup("exif_camera_model"), g_strdup("Z6"));
  g_hash_table_insert(exif_request.form_fields, g_strdup("exif_taken_at"), g_strdup("2025:01:01 09:00:00"));
  g_assert_true(philatelist_http_dispatch_request(&config, &exif_request, &exif_response));
  g_assert_cmpuint(exif_response.status_code, ==, 303);

  g_assert_true(philatelist_stamp_get_by_id(&config, sid, &stamp, &error));
  g_assert_no_error(error);
  g_assert_nonnull(stamp);
  g_assert_cmpstr(stamp->exif_camera_make, ==, "Nikon");
  g_assert_cmpstr(stamp->exif_camera_model, ==, "Z6");
  g_assert_cmpstr(stamp->exif_taken_at, ==, "2025:01:01 09:00:00");

  philatelist_stamp_free(stamp);
  clear_request(&login_request);
  clear_request(&exif_request);
  philatelist_http_response_clear(&login_response);
  philatelist_http_response_clear(&exif_response);
  g_free(cookie_value);
  g_free(session_token);
  g_free(csrf_token);
  g_free(session_cookie);
  g_free(path);
  clear_inline_config(&config);
  g_remove(db_path);
  g_free(db_path);
  g_free(migration_dir);
}

static void
test_admin_batch_upload_creates_multiple_stamps(void)
{
  gchar *db_path = g_build_filename(g_get_tmp_dir(), "philatelist-http-batch.db", NULL);
  gchar *migration_dir = project_migrations_dir();
  PhilatelistConfig config;
  PhilatelistHttpRequest login_request = { 0 };
  PhilatelistHttpRequest create_request = { 0 };
  PhilatelistHttpResponse login_response = { 0 };
  PhilatelistHttpResponse create_response = { 0 };
  GPtrArray *stamps = NULL;
  gchar *cookie_value = NULL;
  gchar *session_token = NULL;
  gchar *csrf_token = NULL;
  gchar *session_cookie = NULL;
  gint64 cid = 0;
  GError *error = NULL;

  g_remove(db_path);
  init_sqlite_config(&config, db_path, migration_dir);
  g_assert_true(philatelist_migrate_apply_pending(&config, NULL, &error));
  g_assert_no_error(error);
  g_assert_true(philatelist_auth_create_admin(&config, "admin", "password123", &error));
  g_assert_no_error(error);
  g_assert_true(philatelist_collection_create(&config, "album", "Album", "", TRUE, &cid, &error));
  g_assert_no_error(error);

  init_request(&login_request, "POST", "/admin/login");
  g_hash_table_insert(login_request.form_fields, g_strdup("username"), g_strdup("admin"));
  g_hash_table_insert(login_request.form_fields, g_strdup("password"), g_strdup("password123"));
  g_assert_true(philatelist_http_dispatch_request(&config, &login_request, &login_response));
  cookie_value = g_strdup(g_hash_table_lookup(login_response.headers, "Set-Cookie"));
  split_session_cookie(cookie_value, &session_token, &csrf_token, &session_cookie);

  /* 同名字段 image 提交两个文件 → 批量创建两个邮票（§4 多文件上传）。 */
  init_request(&create_request, "POST", "/admin/stamps");
  g_hash_table_insert(create_request.cookies, g_strdup("philatelist_session"), g_strdup(session_cookie));
  g_hash_table_insert(create_request.form_fields, g_strdup("csrf_token"), g_strdup(csrf_token));
  g_hash_table_insert(create_request.form_fields, g_strdup("collection_slug"), g_strdup("album"));
  g_hash_table_insert(create_request.form_fields, g_strdup("title"), g_strdup("batch"));
  request_add_file(&create_request, "image",
                   philatelist_http_upload_new("a.jpg", "image/jpeg",
                                               (const guint8 *) "\xff\xd8\xff\xe0\x00\x10JFIF\x00\x01", 11));
  request_add_file(&create_request, "image",
                   philatelist_http_upload_new("b.jpg", "image/jpeg",
                                               (const guint8 *) "\xff\xd8\xff\xe0\x00\x10JFIF\x00\x02", 11));
  g_assert_true(philatelist_http_dispatch_request(&config, &create_request, &create_response));
  g_assert_cmpuint(create_response.status_code, ==, 303);

  stamps = philatelist_stamp_list_for_collection(&config, cid, &error);
  g_assert_no_error(error);
  g_assert_nonnull(stamps);
  g_assert_cmpuint(stamps->len, ==, 2);
  g_ptr_array_unref(stamps);

  clear_request(&login_request);
  clear_request(&create_request);
  philatelist_http_response_clear(&login_response);
  philatelist_http_response_clear(&create_response);
  g_free(cookie_value);
  g_free(session_token);
  g_free(csrf_token);
  g_free(session_cookie);
  clear_inline_config(&config);
  g_remove(db_path);
  g_free(db_path);
  g_free(migration_dir);
}

/* /admin/backup GET 在 backup.enabled 关闭时返回 403（即使已认证）（§9.1）。 */
static void
test_admin_backup_get_returns_403_when_disabled(void)
{
  gchar *db_path = g_build_filename(g_get_tmp_dir(), "philatelist-http-backup-disabled.db", NULL);
  gchar *migration_dir = project_migrations_dir();
  PhilatelistConfig config;
  PhilatelistHttpRequest login_request = { 0 };
  PhilatelistHttpRequest backup_request = { 0 };
  PhilatelistHttpResponse login_response = { 0 };
  PhilatelistHttpResponse backup_response = { 0 };
  gchar *cookie_value = NULL;
  gchar *session_token = NULL;
  gchar *csrf_token = NULL;
  gchar *session_cookie = NULL;
  GError *error = NULL;

  g_remove(db_path);
  init_sqlite_config(&config, db_path, migration_dir);
  config.backup_enabled = FALSE; /* 默认即 FALSE，显式设置以表明意图 */
  g_assert_true(philatelist_migrate_apply_pending(&config, NULL, &error));
  g_assert_no_error(error);
  g_assert_true(philatelist_auth_create_admin(&config, "admin", "password123", &error));
  g_assert_no_error(error);

  init_request(&login_request, "POST", "/admin/login");
  g_hash_table_insert(login_request.form_fields, g_strdup("username"), g_strdup("admin"));
  g_hash_table_insert(login_request.form_fields, g_strdup("password"), g_strdup("password123"));
  g_assert_true(philatelist_http_dispatch_request(&config, &login_request, &login_response));
  cookie_value = g_strdup(g_hash_table_lookup(login_response.headers, "Set-Cookie"));
  split_session_cookie(cookie_value, &session_token, &csrf_token, &session_cookie);

  /* 已认证管理员，但 backup.enabled=FALSE → 403。 */
  init_request(&backup_request, "GET", "/admin/backup");
  g_hash_table_insert(backup_request.cookies, g_strdup("philatelist_session"), g_strdup(session_cookie));
  g_assert_true(philatelist_http_dispatch_request(&config, &backup_request, &backup_response));
  g_assert_cmpuint(backup_response.status_code, ==, 403);

  g_free(cookie_value);
  g_free(session_token);
  g_free(csrf_token);
  g_free(session_cookie);
  clear_request(&login_request);
  clear_request(&backup_request);
  philatelist_http_response_clear(&login_response);
  philatelist_http_response_clear(&backup_response);
  clear_inline_config(&config);
  g_remove(db_path);
  g_free(db_path);
  g_free(migration_dir);
}

/* /admin/backup GET 在 backup.enabled 开启且已认证时返回 200（§9.1）。 */
static void
test_admin_backup_get_returns_200_when_enabled_and_authenticated(void)
{
  gchar *db_path = g_build_filename(g_get_tmp_dir(), "philatelist-http-backup-enabled.db", NULL);
  gchar *migration_dir = project_migrations_dir();
  PhilatelistConfig config;
  PhilatelistHttpRequest login_request = { 0 };
  PhilatelistHttpRequest backup_request = { 0 };
  PhilatelistHttpResponse login_response = { 0 };
  PhilatelistHttpResponse backup_response = { 0 };
  gchar *cookie_value = NULL;
  gchar *session_token = NULL;
  gchar *csrf_token = NULL;
  gchar *session_cookie = NULL;
  GError *error = NULL;

  g_remove(db_path);
  init_sqlite_config(&config, db_path, migration_dir);
  config.backup_enabled = TRUE;
  g_assert_true(philatelist_migrate_apply_pending(&config, NULL, &error));
  g_assert_no_error(error);
  g_assert_true(philatelist_auth_create_admin(&config, "admin", "password123", &error));
  g_assert_no_error(error);

  init_request(&login_request, "POST", "/admin/login");
  g_hash_table_insert(login_request.form_fields, g_strdup("username"), g_strdup("admin"));
  g_hash_table_insert(login_request.form_fields, g_strdup("password"), g_strdup("password123"));
  g_assert_true(philatelist_http_dispatch_request(&config, &login_request, &login_response));
  cookie_value = g_strdup(g_hash_table_lookup(login_response.headers, "Set-Cookie"));
  split_session_cookie(cookie_value, &session_token, &csrf_token, &session_cookie);

  /* 已认证 + backup.enabled=TRUE → 200。 */
  init_request(&backup_request, "GET", "/admin/backup");
  g_hash_table_insert(backup_request.cookies, g_strdup("philatelist_session"), g_strdup(session_cookie));
  g_assert_true(philatelist_http_dispatch_request(&config, &backup_request, &backup_response));
  g_assert_cmpuint(backup_response.status_code, ==, 200);

  g_free(cookie_value);
  g_free(session_token);
  g_free(csrf_token);
  g_free(session_cookie);
  clear_request(&login_request);
  clear_request(&backup_request);
  philatelist_http_response_clear(&login_response);
  philatelist_http_response_clear(&backup_response);
  clear_inline_config(&config);
  g_remove(db_path);
  g_free(db_path);
  g_free(migration_dir);
}

/* /admin/backup POST 缺少 CSRF 时返回 403（§9.1）。 */
static void
test_admin_backup_post_rejects_missing_csrf(void)
{
  gchar *db_path = g_build_filename(g_get_tmp_dir(), "philatelist-http-backup-csrf.db", NULL);
  gchar *migration_dir = project_migrations_dir();
  PhilatelistConfig config;
  PhilatelistHttpRequest login_request = { 0 };
  PhilatelistHttpRequest backup_request = { 0 };
  PhilatelistHttpResponse login_response = { 0 };
  PhilatelistHttpResponse backup_response = { 0 };
  gchar *cookie_value = NULL;
  gchar *session_token = NULL;
  gchar *csrf_token = NULL;
  gchar *session_cookie = NULL;
  GError *error = NULL;

  g_remove(db_path);
  init_sqlite_config(&config, db_path, migration_dir);
  config.backup_enabled = TRUE;
  g_assert_true(philatelist_migrate_apply_pending(&config, NULL, &error));
  g_assert_no_error(error);
  g_assert_true(philatelist_auth_create_admin(&config, "admin", "password123", &error));
  g_assert_no_error(error);

  init_request(&login_request, "POST", "/admin/login");
  g_hash_table_insert(login_request.form_fields, g_strdup("username"), g_strdup("admin"));
  g_hash_table_insert(login_request.form_fields, g_strdup("password"), g_strdup("password123"));
  g_assert_true(philatelist_http_dispatch_request(&config, &login_request, &login_response));
  cookie_value = g_strdup(g_hash_table_lookup(login_response.headers, "Set-Cookie"));
  split_session_cookie(cookie_value, &session_token, &csrf_token, &session_cookie);

  /* 已认证但 POST 不带 csrf_token → 403。 */
  init_request(&backup_request, "POST", "/admin/backup");
  g_hash_table_insert(backup_request.cookies, g_strdup("philatelist_session"), g_strdup(session_cookie));
  g_assert_true(philatelist_http_dispatch_request(&config, &backup_request, &backup_response));
  g_assert_cmpuint(backup_response.status_code, ==, 403);

  g_free(cookie_value);
  g_free(session_token);
  g_free(csrf_token);
  g_free(session_cookie);
  clear_request(&login_request);
  clear_request(&backup_request);
  philatelist_http_response_clear(&login_response);
  philatelist_http_response_clear(&backup_response);
  clear_inline_config(&config);
  g_remove(db_path);
  g_free(db_path);
  g_free(migration_dir);
}

int
main(int argc, char **argv)
{
  g_test_init(&argc, &argv, NULL);
  g_log_set_always_fatal(G_LOG_LEVEL_ERROR);

  g_test_add_func("/http/dispatch/public-homepage", test_dispatches_public_homepage);
  g_test_add_func("/http/dispatch/admin-can-create-password-protected-share-link",
                  test_admin_can_create_password_protected_share_link);
  g_test_add_func("/http/dispatch/share-password-form-and-unlock-private-collection",
                  test_share_password_form_and_unlock_private_collection);
  g_test_add_func("/http/dispatch/admin-login-form", test_dispatches_admin_login_form);
  g_test_add_func("/http/dispatch/rejects-invalid-admin-login-post",
                  test_rejects_invalid_admin_login_post);
  g_test_add_func("/http/dispatch/logs-in-admin-and-sets-session-cookie",
                  test_logs_in_admin_and_sets_session_cookie);
  g_test_add_func("/http/dispatch/requires-session-cookie-for-admin-page",
                  test_requires_session_cookie_for_admin_page);
  g_test_add_func("/http/dispatch/allows-admin-page-with-valid-session-cookie",
                  test_allows_admin_page_with_valid_session_cookie);
  g_test_add_func("/http/dispatch/rejects-admin-collection-create-without-csrf",
                  test_rejects_admin_collection_create_without_csrf);
  g_test_add_func("/http/dispatch/logout-revokes-session-cookie",
                  test_logout_revokes_session_cookie);
  g_test_add_func("/http/dispatch/admin-can-edit-collection",
                  test_admin_can_edit_collection);
  g_test_add_func("/http/dispatch/admin-can-delete-collection",
                  test_admin_can_delete_collection);
  g_test_add_func("/http/dispatch/admin-can-view-collection-history-and-restore-revision",
                  test_admin_can_view_collection_history_and_restore_revision);
  g_test_add_func("/http/dispatch/admin-can-create-collection-and-stamp-and-public-pages-show-them",
                  test_admin_can_create_collection_and_stamp_and_public_pages_show_them);
  g_test_add_func("/http/dispatch/search-returns-public-matches",
                  test_search_returns_public_matches);
  g_test_add_func("/http/server/starts-with-configured-bind-address",
                  test_starts_with_configured_http_bind_address);
  g_test_add_func("/http/server/rejects-invalid-bind-address",
                  test_rejects_invalid_http_bind_address);
  g_test_add_func("/http/dispatch/returns-not-found-for-unknown-paths",
                  test_returns_not_found_for_unknown_paths);
  g_test_add_func("/http/dispatch/media-serves-public-blocks-private",
                  test_media_serves_public_image_and_blocks_private);
  g_test_add_func("/http/dispatch/media-serves-private-to-authenticated-admin",
                  test_media_serves_private_image_to_authenticated_admin);
  g_test_add_func("/http/dispatch/stamp-comment-submission-and-honeypot",
                  test_stamp_comment_submission_and_honeypot);
  g_test_add_func("/http/dispatch/stamp-comment-post-is-rate-limited-per-ip",
                  test_stamp_comment_post_is_rate_limited_per_ip);
  g_test_add_func("/http/dispatch/admin-comment-moderation-queue-and-approve",
                  test_admin_comment_moderation_queue_and_approve);
  g_test_add_func("/http/dispatch/admin-stamp-upload-extracts-exif",
                  test_admin_stamp_upload_extracts_exif);
  g_test_add_func("/http/dispatch/media-conditional-request-returns-304",
                  test_media_conditional_request_returns_304);
  g_test_add_func("/http/dispatch/stamp-detail-honors-accept-language",
                  test_stamp_detail_page_honors_accept_language);
  g_test_add_func("/http/dispatch/responses-carry-security-headers",
                  test_responses_carry_security_headers);
  g_test_add_func("/http/dispatch/media-path-traversal-is-blocked",
                  test_media_path_traversal_is_blocked);
  g_test_add_func("/http/dispatch/admin-can-edit-stamp-exif",
                  test_admin_can_edit_stamp_exif);
  g_test_add_func("/http/dispatch/admin-batch-upload-creates-multiple-stamps",
                  test_admin_batch_upload_creates_multiple_stamps);
  g_test_add_func("/http/server/serves-homepage-with-security-headers-over-real-http",
                  test_real_server_serves_homepage_with_security_headers);
  g_test_add_func("/http/server/handles-form-post-login-over-real-http",
                  test_real_server_handles_form_post_login);
  g_test_add_func("/http/dispatch/admin-backup-get-returns-403-when-disabled",
                  test_admin_backup_get_returns_403_when_disabled);
  g_test_add_func("/http/dispatch/admin-backup-get-returns-200-when-enabled-and-authenticated",
                  test_admin_backup_get_returns_200_when_enabled_and_authenticated);
  g_test_add_func("/http/dispatch/admin-backup-post-rejects-missing-csrf",
                  test_admin_backup_post_rejects_missing_csrf);
  return g_test_run();
}
