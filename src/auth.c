#include "philatelist/auth.h"

#include <sodium.h>

#include "db_internal.h"
#include "philatelist/db.h"
#include "philatelist/input.h"

#define PHILATELIST_AUTH_USERNAME_MAX 64
#define PHILATELIST_AUTH_PASSWORD_MIN 8
#define PHILATELIST_AUTH_PASSWORD_MAX 256

static gboolean
ensure_sodium_ready(GError **error)
{
  if (sodium_init() < 0) {
    g_set_error(error,
                PHILATELIST_AUTH_ERROR,
                PHILATELIST_AUTH_ERROR_HASH_FAILED,
                "failed to initialize password hashing backend");
    return FALSE;
  }

  return TRUE;
}

static gboolean
normalize_username(const gchar *raw_username,
                   gchar **normalized_username,
                   GError **error)
{
  GError *local_error = NULL;

  if (!philatelist_input_normalize(raw_username,
                                   PHILATELIST_AUTH_USERNAME_MAX,
                                   normalized_username,
                                   &local_error)) {
    g_set_error(error,
                PHILATELIST_AUTH_ERROR,
                PHILATELIST_AUTH_ERROR_INVALID_USERNAME,
                "%s",
                local_error != NULL ? local_error->message : "invalid username");
    g_clear_error(&local_error);
    return FALSE;
  }

  return TRUE;
}

static gboolean
validate_password(const gchar *password,
                  GError **error)
{
  gsize length = 0;

  if (password == NULL || !g_utf8_validate(password, -1, NULL)) {
    g_set_error(error,
                PHILATELIST_AUTH_ERROR,
                PHILATELIST_AUTH_ERROR_INVALID_PASSWORD,
                "password must be valid UTF-8");
    return FALSE;
  }

  length = strlen(password);
  if (length < PHILATELIST_AUTH_PASSWORD_MIN || length > PHILATELIST_AUTH_PASSWORD_MAX) {
    g_set_error(error,
                PHILATELIST_AUTH_ERROR,
                PHILATELIST_AUTH_ERROR_INVALID_PASSWORD,
                "password length must be between %u and %u characters",
                PHILATELIST_AUTH_PASSWORD_MIN,
                PHILATELIST_AUTH_PASSWORD_MAX);
    return FALSE;
  }

  return TRUE;
}

static gboolean
sqlite_create_admin(PhilatelistDb *db,
                    const gchar *username,
                    const gchar *password_hash,
                    GError **error)
{
  sqlite3_stmt *stmt = NULL;
  gboolean ok = FALSE;
  int rc = SQLITE_ERROR;

  rc = sqlite3_prepare_v2(db->handle.sqlite,
                          "INSERT INTO admin_users(username, password_hash) VALUES (?, ?)",
                          -1,
                          &stmt,
                          NULL);
  if (rc != SQLITE_OK) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to prepare sqlite admin insert");
    return FALSE;
  }

  sqlite3_bind_text(stmt, 1, username, -1, SQLITE_TRANSIENT);
  sqlite3_bind_text(stmt, 2, password_hash, -1, SQLITE_TRANSIENT);
  rc = sqlite3_step(stmt);
  if (rc == SQLITE_CONSTRAINT) {
    g_set_error(error,
                PHILATELIST_AUTH_ERROR,
                PHILATELIST_AUTH_ERROR_ALREADY_EXISTS,
                "admin user already exists: %s",
                username);
  } else if (rc != SQLITE_DONE) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to insert sqlite admin user");
  } else {
    ok = TRUE;
  }

  sqlite3_finalize(stmt);
  return ok;
}

static GPtrArray *
sqlite_list_admins(PhilatelistDb *db,
                   GError **error)
{
  sqlite3_stmt *stmt = NULL;
  GPtrArray *usernames = g_ptr_array_new_with_free_func(g_free);
  int rc = SQLITE_ERROR;

  rc = sqlite3_prepare_v2(db->handle.sqlite,
                          "SELECT username FROM admin_users ORDER BY username ASC",
                          -1,
                          &stmt,
                          NULL);
  if (rc != SQLITE_OK) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to prepare sqlite admin list");
    g_ptr_array_unref(usernames);
    return NULL;
  }

  while ((rc = sqlite3_step(stmt)) == SQLITE_ROW) {
    const gchar *username = (const gchar *) sqlite3_column_text(stmt, 0);
    g_ptr_array_add(usernames, g_strdup(username != NULL ? username : ""));
  }

  if (rc != SQLITE_DONE) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to query sqlite admin list");
    sqlite3_finalize(stmt);
    g_ptr_array_unref(usernames);
    return NULL;
  }

  sqlite3_finalize(stmt);
  return usernames;
}

static gboolean
sqlite_fetch_password_hash(PhilatelistDb *db,
                           const gchar *username,
                           gchar **password_hash,
                           GError **error)
{
  sqlite3_stmt *stmt = NULL;
  int rc = SQLITE_ERROR;

  *password_hash = NULL;

  rc = sqlite3_prepare_v2(db->handle.sqlite,
                          "SELECT password_hash FROM admin_users WHERE username = ? LIMIT 1",
                          -1,
                          &stmt,
                          NULL);
  if (rc != SQLITE_OK) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to prepare sqlite password lookup");
    return FALSE;
  }

  sqlite3_bind_text(stmt, 1, username, -1, SQLITE_TRANSIENT);
  rc = sqlite3_step(stmt);
  if (rc == SQLITE_ROW) {
    const gchar *value = (const gchar *) sqlite3_column_text(stmt, 0);
    *password_hash = g_strdup(value != NULL ? value : "");
  } else if (rc != SQLITE_DONE) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to read sqlite password hash");
    sqlite3_finalize(stmt);
    return FALSE;
  }

  sqlite3_finalize(stmt);
  return TRUE;
}

static gboolean
sqlite_update_password(PhilatelistDb *db,
                       const gchar *username,
                       const gchar *password_hash,
                       gboolean *updated,
                       GError **error)
{
  sqlite3_stmt *stmt = NULL;
  int rc = SQLITE_ERROR;

  *updated = FALSE;

  rc = sqlite3_prepare_v2(db->handle.sqlite,
                          "UPDATE admin_users SET password_hash = ? WHERE username = ?",
                          -1,
                          &stmt,
                          NULL);
  if (rc != SQLITE_OK) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to prepare sqlite password update");
    return FALSE;
  }

  sqlite3_bind_text(stmt, 1, password_hash, -1, SQLITE_TRANSIENT);
  sqlite3_bind_text(stmt, 2, username, -1, SQLITE_TRANSIENT);
  rc = sqlite3_step(stmt);
  if (rc != SQLITE_DONE) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to update sqlite password hash");
    sqlite3_finalize(stmt);
    return FALSE;
  }

  *updated = sqlite3_changes(db->handle.sqlite) > 0;
  sqlite3_finalize(stmt);
  return TRUE;
}

static gboolean
sqlite_delete_admin(PhilatelistDb *db,
                    const gchar *username,
                    gboolean *deleted,
                    GError **error)
{
  sqlite3_stmt *stmt = NULL;
  int rc = SQLITE_ERROR;

  *deleted = FALSE;

  rc = sqlite3_prepare_v2(db->handle.sqlite,
                          "DELETE FROM admin_users WHERE username = ?",
                          -1,
                          &stmt,
                          NULL);
  if (rc != SQLITE_OK) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to prepare sqlite admin delete");
    return FALSE;
  }

  sqlite3_bind_text(stmt, 1, username, -1, SQLITE_TRANSIENT);
  rc = sqlite3_step(stmt);
  if (rc != SQLITE_DONE) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to delete sqlite admin user");
    sqlite3_finalize(stmt);
    return FALSE;
  }

  *deleted = sqlite3_changes(db->handle.sqlite) > 0;
  sqlite3_finalize(stmt);
  return TRUE;
}

static gboolean
mariadb_create_admin(PhilatelistDb *db,
                     const gchar *username,
                     const gchar *password_hash,
                     GError **error)
{
  MYSQL_STMT *stmt = mysql_stmt_init(db->handle.mariadb);
  MYSQL_BIND params[2];
  unsigned long username_length = (unsigned long) strlen(username);
  unsigned long hash_length = (unsigned long) strlen(password_hash);
  gboolean ok = FALSE;

  if (stmt == NULL) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to initialize mariadb statement");
    return FALSE;
  }

  memset(params, 0, sizeof(params));
  if (mysql_stmt_prepare(stmt,
                         "INSERT INTO admin_users(username, password_hash) VALUES (?, ?)",
                         (unsigned long) strlen("INSERT INTO admin_users(username, password_hash) VALUES (?, ?)")) != 0) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to prepare mariadb admin insert: %s",
                mysql_stmt_error(stmt));
    mysql_stmt_close(stmt);
    return FALSE;
  }

  params[0].buffer_type = MYSQL_TYPE_STRING;
  params[0].buffer = (char *) username;
  params[0].buffer_length = username_length;
  params[0].length = &username_length;
  params[1].buffer_type = MYSQL_TYPE_STRING;
  params[1].buffer = (char *) password_hash;
  params[1].buffer_length = hash_length;
  params[1].length = &hash_length;

  if (mysql_stmt_bind_param(stmt, params) != 0 || mysql_stmt_execute(stmt) != 0) {
    if (mysql_stmt_errno(stmt) == 1062) {
      g_set_error(error,
                  PHILATELIST_AUTH_ERROR,
                  PHILATELIST_AUTH_ERROR_ALREADY_EXISTS,
                  "admin user already exists: %s",
                  username);
    } else {
      g_set_error(error,
                  PHILATELIST_DB_ERROR,
                  PHILATELIST_DB_ERROR_QUERY_FAILED,
                  "failed to insert mariadb admin user: %s",
                  mysql_stmt_error(stmt));
    }
  } else {
    ok = TRUE;
  }

  mysql_stmt_close(stmt);
  return ok;
}

static GPtrArray *
mariadb_list_admins(PhilatelistDb *db,
                    GError **error)
{
  MYSQL_STMT *stmt = mysql_stmt_init(db->handle.mariadb);
  MYSQL_BIND result_bind[1];
  gchar username[256];
  unsigned long username_length = 0;
  my_bool is_null = 0;
  int fetch_rc = 0;
  GPtrArray *usernames = g_ptr_array_new_with_free_func(g_free);

  if (stmt == NULL) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to initialize mariadb list statement");
    g_ptr_array_unref(usernames);
    return NULL;
  }

  memset(result_bind, 0, sizeof(result_bind));
  memset(username, 0, sizeof(username));

  if (mysql_stmt_prepare(stmt,
                         "SELECT username FROM admin_users ORDER BY username ASC",
                         (unsigned long) strlen("SELECT username FROM admin_users ORDER BY username ASC")) != 0 ||
      mysql_stmt_execute(stmt) != 0) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to query mariadb admin list: %s",
                mysql_stmt_error(stmt));
    mysql_stmt_close(stmt);
    g_ptr_array_unref(usernames);
    return NULL;
  }

  result_bind[0].buffer_type = MYSQL_TYPE_STRING;
  result_bind[0].buffer = username;
  result_bind[0].buffer_length = sizeof(username);
  result_bind[0].length = &username_length;
  result_bind[0].is_null = &is_null;

  if (mysql_stmt_bind_result(stmt, result_bind) != 0) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to bind mariadb admin list result: %s",
                mysql_stmt_error(stmt));
    mysql_stmt_close(stmt);
    g_ptr_array_unref(usernames);
    return NULL;
  }

  while ((fetch_rc = mysql_stmt_fetch(stmt)) == 0 || fetch_rc == MYSQL_DATA_TRUNCATED) {
    username[MIN(username_length, sizeof(username) - 1)] = '\0';
    if (!is_null) {
      g_ptr_array_add(usernames, g_strdup(username));
    }
  }

  if (fetch_rc != MYSQL_NO_DATA) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to fetch mariadb admin list: %s",
                mysql_stmt_error(stmt));
    mysql_stmt_close(stmt);
    g_ptr_array_unref(usernames);
    return NULL;
  }

  mysql_stmt_close(stmt);
  return usernames;
}

static gboolean
mariadb_fetch_password_hash(PhilatelistDb *db,
                            const gchar *username,
                            gchar **password_hash,
                            GError **error)
{
  MYSQL_STMT *stmt = mysql_stmt_init(db->handle.mariadb);
  MYSQL_BIND params[1];
  MYSQL_BIND result_bind[1];
  unsigned long username_length = (unsigned long) strlen(username);
  gchar hash[crypto_pwhash_STRBYTES];
  unsigned long hash_length = 0;
  my_bool is_null = 0;
  int fetch_rc = 0;

  *password_hash = NULL;

  if (stmt == NULL) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to initialize mariadb password lookup");
    return FALSE;
  }

  memset(params, 0, sizeof(params));
  memset(result_bind, 0, sizeof(result_bind));
  memset(hash, 0, sizeof(hash));

  if (mysql_stmt_prepare(stmt,
                         "SELECT password_hash FROM admin_users WHERE username = ? LIMIT 1",
                         (unsigned long) strlen("SELECT password_hash FROM admin_users WHERE username = ? LIMIT 1")) != 0) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to prepare mariadb password lookup: %s",
                mysql_stmt_error(stmt));
    mysql_stmt_close(stmt);
    return FALSE;
  }

  params[0].buffer_type = MYSQL_TYPE_STRING;
  params[0].buffer = (char *) username;
  params[0].buffer_length = username_length;
  params[0].length = &username_length;
  if (mysql_stmt_bind_param(stmt, params) != 0 || mysql_stmt_execute(stmt) != 0) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to execute mariadb password lookup: %s",
                mysql_stmt_error(stmt));
    mysql_stmt_close(stmt);
    return FALSE;
  }

  result_bind[0].buffer_type = MYSQL_TYPE_STRING;
  result_bind[0].buffer = hash;
  result_bind[0].buffer_length = sizeof(hash);
  result_bind[0].length = &hash_length;
  result_bind[0].is_null = &is_null;
  if (mysql_stmt_bind_result(stmt, result_bind) != 0) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to bind mariadb password result: %s",
                mysql_stmt_error(stmt));
    mysql_stmt_close(stmt);
    return FALSE;
  }

  fetch_rc = mysql_stmt_fetch(stmt);
  if (fetch_rc == 0 || fetch_rc == MYSQL_DATA_TRUNCATED) {
    hash[MIN(hash_length, sizeof(hash) - 1)] = '\0';
    if (!is_null) {
      *password_hash = g_strdup(hash);
    }
  } else if (fetch_rc != MYSQL_NO_DATA) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to fetch mariadb password hash: %s",
                mysql_stmt_error(stmt));
    mysql_stmt_close(stmt);
    return FALSE;
  }

  mysql_stmt_close(stmt);
  return TRUE;
}

static gboolean
mariadb_update_password(PhilatelistDb *db,
                        const gchar *username,
                        const gchar *password_hash,
                        gboolean *updated,
                        GError **error)
{
  MYSQL_STMT *stmt = mysql_stmt_init(db->handle.mariadb);
  MYSQL_BIND params[2];
  unsigned long username_length = (unsigned long) strlen(username);
  unsigned long hash_length = (unsigned long) strlen(password_hash);

  *updated = FALSE;

  if (stmt == NULL) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to initialize mariadb password update");
    return FALSE;
  }

  memset(params, 0, sizeof(params));
  if (mysql_stmt_prepare(stmt,
                         "UPDATE admin_users SET password_hash = ? WHERE username = ?",
                         (unsigned long) strlen("UPDATE admin_users SET password_hash = ? WHERE username = ?")) != 0) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to prepare mariadb password update: %s",
                mysql_stmt_error(stmt));
    mysql_stmt_close(stmt);
    return FALSE;
  }

  params[0].buffer_type = MYSQL_TYPE_STRING;
  params[0].buffer = (char *) password_hash;
  params[0].buffer_length = hash_length;
  params[0].length = &hash_length;
  params[1].buffer_type = MYSQL_TYPE_STRING;
  params[1].buffer = (char *) username;
  params[1].buffer_length = username_length;
  params[1].length = &username_length;

  if (mysql_stmt_bind_param(stmt, params) != 0 || mysql_stmt_execute(stmt) != 0) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to execute mariadb password update: %s",
                mysql_stmt_error(stmt));
    mysql_stmt_close(stmt);
    return FALSE;
  }

  *updated = mysql_stmt_affected_rows(stmt) > 0;
  mysql_stmt_close(stmt);
  return TRUE;
}

static gboolean
mariadb_delete_admin(PhilatelistDb *db,
                     const gchar *username,
                     gboolean *deleted,
                     GError **error)
{
  MYSQL_STMT *stmt = mysql_stmt_init(db->handle.mariadb);
  MYSQL_BIND params[1];
  unsigned long username_length = (unsigned long) strlen(username);

  *deleted = FALSE;

  if (stmt == NULL) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to initialize mariadb admin delete");
    return FALSE;
  }

  memset(params, 0, sizeof(params));
  if (mysql_stmt_prepare(stmt,
                         "DELETE FROM admin_users WHERE username = ?",
                         (unsigned long) strlen("DELETE FROM admin_users WHERE username = ?")) != 0) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to prepare mariadb admin delete: %s",
                mysql_stmt_error(stmt));
    mysql_stmt_close(stmt);
    return FALSE;
  }

  params[0].buffer_type = MYSQL_TYPE_STRING;
  params[0].buffer = (char *) username;
  params[0].buffer_length = username_length;
  params[0].length = &username_length;

  if (mysql_stmt_bind_param(stmt, params) != 0 || mysql_stmt_execute(stmt) != 0) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to execute mariadb admin delete: %s",
                mysql_stmt_error(stmt));
    mysql_stmt_close(stmt);
    return FALSE;
  }

  *deleted = mysql_stmt_affected_rows(stmt) > 0;
  mysql_stmt_close(stmt);
  return TRUE;
}

GQuark
philatelist_auth_error_quark(void)
{
  return g_quark_from_static_string("philatelist-auth-error");
}

gboolean
philatelist_auth_hash_password(const gchar *password,
                               gchar **password_hash,
                               GError **error)
{
  gchar *hash_buffer = NULL;

  g_return_val_if_fail(password_hash != NULL, FALSE);
  *password_hash = NULL;

  if (!validate_password(password, error) || !ensure_sodium_ready(error)) {
    return FALSE;
  }

  hash_buffer = g_malloc0(crypto_pwhash_STRBYTES);
  if (crypto_pwhash_str(hash_buffer,
                        password,
                        strlen(password),
                        crypto_pwhash_OPSLIMIT_INTERACTIVE,
                        crypto_pwhash_MEMLIMIT_INTERACTIVE) != 0) {
    g_set_error(error,
                PHILATELIST_AUTH_ERROR,
                PHILATELIST_AUTH_ERROR_HASH_FAILED,
                "failed to hash password");
    g_free(hash_buffer);
    return FALSE;
  }

  *password_hash = hash_buffer;
  return TRUE;
}

gboolean
philatelist_auth_verify_password(const gchar *password,
                                 const gchar *password_hash)
{
  if (password == NULL || password_hash == NULL) {
    return FALSE;
  }

  if (!validate_password(password, NULL) || sodium_init() < 0) {
    return FALSE;
  }

  return crypto_pwhash_str_verify(password_hash, password, strlen(password)) == 0;
}

gboolean
philatelist_auth_create_admin(const PhilatelistConfig *config,
                              const gchar *username,
                              const gchar *password,
                              GError **error)
{
  PhilatelistDb *db = NULL;
  gchar *normalized_username = NULL;
  gchar *password_hash = NULL;
  gboolean ok = FALSE;

  if (!normalize_username(username, &normalized_username, error) ||
      !philatelist_auth_hash_password(password, &password_hash, error)) {
    g_free(normalized_username);
    g_free(password_hash);
    return FALSE;
  }

  db = philatelist_db_open(config, error);
  if (db == NULL) {
    g_free(normalized_username);
    g_free(password_hash);
    return FALSE;
  }

  if (db->backend == PHILATELIST_DB_BACKEND_SQLITE) {
    ok = sqlite_create_admin(db, normalized_username, password_hash, error);
  } else {
    ok = mariadb_create_admin(db, normalized_username, password_hash, error);
  }

  philatelist_db_close(db);
  g_free(normalized_username);
  g_free(password_hash);
  return ok;
}

GPtrArray *
philatelist_auth_list_admin_usernames(const PhilatelistConfig *config,
                                      GError **error)
{
  PhilatelistDb *db = philatelist_db_open(config, error);
  GPtrArray *result = NULL;

  if (db == NULL) {
    return NULL;
  }

  if (db->backend == PHILATELIST_DB_BACKEND_SQLITE) {
    result = sqlite_list_admins(db, error);
  } else {
    result = mariadb_list_admins(db, error);
  }

  philatelist_db_close(db);
  return result;
}

gboolean
philatelist_auth_set_admin_password(const PhilatelistConfig *config,
                                    const gchar *username,
                                    const gchar *password,
                                    gboolean *updated,
                                    GError **error)
{
  PhilatelistDb *db = NULL;
  gchar *normalized_username = NULL;
  gchar *password_hash = NULL;
  gboolean ok = FALSE;

  g_return_val_if_fail(updated != NULL, FALSE);
  *updated = FALSE;

  if (!normalize_username(username, &normalized_username, error) ||
      !philatelist_auth_hash_password(password, &password_hash, error)) {
    g_free(normalized_username);
    g_free(password_hash);
    return FALSE;
  }

  db = philatelist_db_open(config, error);
  if (db == NULL) {
    g_free(normalized_username);
    g_free(password_hash);
    return FALSE;
  }

  if (db->backend == PHILATELIST_DB_BACKEND_SQLITE) {
    ok = sqlite_update_password(db, normalized_username, password_hash, updated, error);
  } else {
    ok = mariadb_update_password(db, normalized_username, password_hash, updated, error);
  }

  philatelist_db_close(db);
  g_free(normalized_username);
  g_free(password_hash);
  return ok;
}

gboolean
philatelist_auth_delete_admin(const PhilatelistConfig *config,
                              const gchar *username,
                              gboolean *deleted,
                              GError **error)
{
  PhilatelistDb *db = NULL;
  gchar *normalized_username = NULL;
  gboolean ok = FALSE;

  g_return_val_if_fail(deleted != NULL, FALSE);
  *deleted = FALSE;

  if (!normalize_username(username, &normalized_username, error)) {
    g_free(normalized_username);
    return FALSE;
  }

  db = philatelist_db_open(config, error);
  if (db == NULL) {
    g_free(normalized_username);
    return FALSE;
  }

  if (db->backend == PHILATELIST_DB_BACKEND_SQLITE) {
    ok = sqlite_delete_admin(db, normalized_username, deleted, error);
  } else {
    ok = mariadb_delete_admin(db, normalized_username, deleted, error);
  }

  philatelist_db_close(db);
  g_free(normalized_username);
  return ok;
}

gboolean
philatelist_auth_authenticate_admin(const PhilatelistConfig *config,
                                    const gchar *username,
                                    const gchar *password,
                                    gboolean *authenticated,
                                    GError **error)
{
  PhilatelistDb *db = NULL;
  gchar *normalized_username = NULL;
  gchar *password_hash = NULL;
  gboolean ok = FALSE;

  g_return_val_if_fail(authenticated != NULL, FALSE);
  *authenticated = FALSE;

  if (!normalize_username(username, &normalized_username, error) ||
      !validate_password(password, error) ||
      !ensure_sodium_ready(error)) {
    g_free(normalized_username);
    return FALSE;
  }

  db = philatelist_db_open(config, error);
  if (db == NULL) {
    g_free(normalized_username);
    return FALSE;
  }

  if (db->backend == PHILATELIST_DB_BACKEND_SQLITE) {
    ok = sqlite_fetch_password_hash(db, normalized_username, &password_hash, error);
  } else {
    ok = mariadb_fetch_password_hash(db, normalized_username, &password_hash, error);
  }

  if (ok && password_hash != NULL) {
    *authenticated = philatelist_auth_verify_password(password, password_hash);
  }

  philatelist_db_close(db);
  g_free(password_hash);
  g_free(normalized_username);
  return ok;
}
