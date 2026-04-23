#include <glib.h>
#include <glib/gstdio.h>

#include "philatelist/auth.h"
#include "philatelist/collection.h"
#include "philatelist/migrate.h"
#include "philatelist/http_server.h"
#include "philatelist/share.h"
#include "philatelist/stamp.h"
#include "philatelist/storage.h"
#include "philatelist/tag.h"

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
                                               (GDestroyNotify) philatelist_http_upload_free);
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
  gchar **parts = NULL;
  const gchar *token = NULL;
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
  parts = g_strsplit(cookie_value, ";", 2);
  token = parts[0] + strlen("philatelist_session=");

  init_request(&share_request, "POST", "/admin/collections/private-album/shares");
  g_hash_table_insert(share_request.cookies,
                      g_strdup("philatelist_session"),
                      g_strdup(token));
  g_hash_table_insert(share_request.form_fields, g_strdup("csrf_token"), g_strdup(token));
  g_hash_table_insert(share_request.form_fields, g_strdup("password"), g_strdup("share-password-123"));
  g_assert_true(philatelist_http_dispatch_request(&config, &share_request, &share_response));
  g_assert_cmpuint(share_response.status_code, ==, 200);
  g_assert_nonnull(g_strstr_len(share_response.body, -1, "/share/"));

  clear_request(&login_request);
  clear_request(&share_request);
  philatelist_http_response_clear(&login_response);
  philatelist_http_response_clear(&share_response);
  g_strfreev(parts);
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
  gchar **parts = NULL;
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

  parts = g_strsplit(cookie_value, ";", 2);
  init_request(&admin_request, "GET", "/admin");
  g_hash_table_insert(admin_request.cookies,
                      g_strdup("philatelist_session"),
                      g_strdup(parts[0] + strlen("philatelist_session=")));
  g_assert_true(philatelist_http_dispatch_request(&config, &admin_request, &admin_response));
  g_assert_cmpuint(admin_response.status_code, ==, 200);
  g_assert_nonnull(g_strstr_len(admin_response.body, -1, "Admin"));
  g_assert_nonnull(g_strstr_len(admin_response.body, -1, "csrf_token"));
  g_assert_nonnull(g_strstr_len(admin_response.body, -1, "/admin/logout"));

  g_strfreev(parts);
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
  gchar **parts = NULL;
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
  parts = g_strsplit(cookie_value, ";", 2);

  init_request(&create_request, "POST", "/admin/collections");
  g_hash_table_insert(create_request.cookies,
                      g_strdup("philatelist_session"),
                      g_strdup(parts[0] + strlen("philatelist_session=")));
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
  g_strfreev(parts);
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
  gchar **parts = NULL;
  const gchar *expired_cookie = NULL;
  const gchar *token = NULL;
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
  parts = g_strsplit(cookie_value, ";", 2);
  token = parts[0] + strlen("philatelist_session=");

  init_request(&logout_request, "POST", "/admin/logout");
  g_hash_table_insert(logout_request.cookies,
                      g_strdup("philatelist_session"),
                      g_strdup(token));
  g_hash_table_insert(logout_request.form_fields,
                      g_strdup("csrf_token"),
                      g_strdup(token));
  g_assert_true(philatelist_http_dispatch_request(&config, &logout_request, &logout_response));
  g_assert_cmpuint(logout_response.status_code, ==, 303);
  g_assert_cmpstr(g_hash_table_lookup(logout_response.headers, "Location"), ==, "/admin/login");
  expired_cookie = g_hash_table_lookup(logout_response.headers, "Set-Cookie");
  g_assert_nonnull(expired_cookie);
  g_assert_nonnull(g_strstr_len(expired_cookie, -1, "Max-Age=0"));

  init_request(&admin_request, "GET", "/admin");
  g_hash_table_insert(admin_request.cookies,
                      g_strdup("philatelist_session"),
                      g_strdup(token));
  g_assert_true(philatelist_http_dispatch_request(&config, &admin_request, &admin_response));
  g_assert_cmpuint(admin_response.status_code, ==, 303);
  g_assert_cmpstr(g_hash_table_lookup(admin_response.headers, "Location"), ==, "/admin/login");

  clear_request(&login_request);
  clear_request(&logout_request);
  clear_request(&admin_request);
  philatelist_http_response_clear(&login_response);
  philatelist_http_response_clear(&logout_response);
  philatelist_http_response_clear(&admin_response);
  g_strfreev(parts);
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
  gchar **parts = NULL;
  const gchar *token = NULL;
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
  parts = g_strsplit(cookie_value, ";", 2);
  token = parts[0] + strlen("philatelist_session=");

  init_request(&edit_form_request, "GET", "/admin/collections/china-1897/edit");
  g_hash_table_insert(edit_form_request.cookies,
                      g_strdup("philatelist_session"),
                      g_strdup(token));
  g_assert_true(philatelist_http_dispatch_request(&config, &edit_form_request, &edit_form_response));
  g_assert_cmpuint(edit_form_response.status_code, ==, 200);
  g_assert_nonnull(g_strstr_len(edit_form_response.body, -1, "value=\"china-1897\""));
  g_assert_nonnull(g_strstr_len(edit_form_response.body, -1, "Original description"));
  g_assert_nonnull(g_strstr_len(edit_form_response.body, -1, "/admin/collections/china-1897/update"));

  init_request(&update_request, "POST", "/admin/collections/china-1897/update");
  g_hash_table_insert(update_request.cookies,
                      g_strdup("philatelist_session"),
                      g_strdup(token));
  g_hash_table_insert(update_request.form_fields, g_strdup("csrf_token"), g_strdup(token));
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
  g_strfreev(parts);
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
  gchar **parts = NULL;
  const gchar *token = NULL;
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
  parts = g_strsplit(cookie_value, ";", 2);
  token = parts[0] + strlen("philatelist_session=");

  init_request(&delete_request, "POST", "/admin/collections/china-1897/delete");
  g_hash_table_insert(delete_request.cookies,
                      g_strdup("philatelist_session"),
                      g_strdup(token));
  g_hash_table_insert(delete_request.form_fields, g_strdup("csrf_token"), g_strdup(token));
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
  g_strfreev(parts);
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
  gchar **parts = NULL;
  const gchar *token = NULL;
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
  parts = g_strsplit(cookie_value, ";", 2);
  token = parts[0] + strlen("philatelist_session=");

  init_request(&history_request, "GET", "/admin/collections/china-revenue/history");
  g_hash_table_insert(history_request.cookies,
                      g_strdup("philatelist_session"),
                      g_strdup(token));
  g_assert_true(philatelist_http_dispatch_request(&config, &history_request, &history_response));
  g_assert_cmpuint(history_response.status_code, ==, 200);
  g_assert_nonnull(g_strstr_len(history_response.body, -1, "修订历史"));
  g_assert_nonnull(g_strstr_len(history_response.body, -1, "restore"));

  init_request(&restore_request, "POST", g_strdup_printf("/admin/collection-revisions/%" G_GINT64_FORMAT "/restore", restore_revision_id));
  g_hash_table_insert(restore_request.cookies,
                      g_strdup("philatelist_session"),
                      g_strdup(token));
  g_hash_table_insert(restore_request.form_fields,
                      g_strdup("csrf_token"),
                      g_strdup(token));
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
  g_strfreev(parts);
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
  gchar **parts = NULL;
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
  parts = g_strsplit(cookie_value, ";", 2);

  init_request(&create_request, "POST", "/admin/collections");
  g_hash_table_insert(create_request.cookies,
                      g_strdup("philatelist_session"),
                      g_strdup(parts[0] + strlen("philatelist_session=")));
  g_hash_table_insert(create_request.form_fields,
                      g_strdup("csrf_token"),
                      g_strdup(parts[0] + strlen("philatelist_session=")));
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
                      g_strdup(parts[0] + strlen("philatelist_session=")));
  g_hash_table_insert(create_stamp_request.form_fields,
                      g_strdup("csrf_token"),
                      g_strdup(parts[0] + strlen("philatelist_session=")));
  g_hash_table_insert(create_stamp_request.form_fields, g_strdup("collection_slug"), g_strdup("china-1897"));
  g_hash_table_insert(create_stamp_request.form_fields, g_strdup("title"), g_strdup("Red Revenue"));
  g_hash_table_insert(create_stamp_request.form_fields, g_strdup("description"), g_strdup("Classic overprint issue"));
  g_hash_table_insert(create_stamp_request.file_fields,
                      g_strdup("image"),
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
                      g_strdup(parts[0] + strlen("philatelist_session=")));
  g_hash_table_insert(create_tag_request.form_fields,
                      g_strdup("csrf_token"),
                      g_strdup(parts[0] + strlen("philatelist_session=")));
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
  g_strfreev(parts);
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
  g_test_add_func("/http/dispatch/returns-not-found-for-unknown-paths",
                  test_returns_not_found_for_unknown_paths);

  return g_test_run();
}
