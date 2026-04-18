#include "philatelist/session.h"

#include <sodium.h>

#include "db_internal.h"
#include "philatelist/input.h"

#define PHILATELIST_SESSION_TOKEN_BYTES 32
#define PHILATELIST_SESSION_TOKEN_HEX_BYTES ((PHILATELIST_SESSION_TOKEN_BYTES * 2) + 1)

static gboolean
ensure_sodium_ready(GError **error)
{
  if (sodium_init() < 0) {
    g_set_error(error,
                PHILATELIST_SESSION_ERROR,
                PHILATELIST_SESSION_ERROR_DB_FAILED,
                "failed to initialize session token backend");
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

  if (!philatelist_input_normalize(raw_username, 64, normalized_username, &local_error)) {
    g_set_error(error,
                PHILATELIST_SESSION_ERROR,
                PHILATELIST_SESSION_ERROR_DB_FAILED,
                "%s",
                local_error != NULL ? local_error->message : "invalid username");
    g_clear_error(&local_error);
    return FALSE;
  }

  return TRUE;
}

static gboolean
validate_token_format(const gchar *session_token,
                      GError **error)
{
  if (session_token == NULL || session_token[0] == '\0' ||
      strlen(session_token) >= PHILATELIST_SESSION_TOKEN_HEX_BYTES) {
    g_set_error(error,
                PHILATELIST_SESSION_ERROR,
                PHILATELIST_SESSION_ERROR_INVALID_TOKEN,
                "invalid session token");
    return FALSE;
  }

  for (const gchar *cursor = session_token; *cursor != '\0'; cursor++) {
    if (!g_ascii_isxdigit(*cursor)) {
      g_set_error(error,
                  PHILATELIST_SESSION_ERROR,
                  PHILATELIST_SESSION_ERROR_INVALID_TOKEN,
                  "invalid session token");
      return FALSE;
    }
  }

  return TRUE;
}

static gchar *
generate_session_token(GError **error)
{
  unsigned char raw[PHILATELIST_SESSION_TOKEN_BYTES];
  gchar *token = NULL;

  if (!ensure_sodium_ready(error)) {
    return NULL;
  }

  randombytes_buf(raw, sizeof(raw));
  token = g_malloc0(PHILATELIST_SESSION_TOKEN_HEX_BYTES);
  sodium_bin2hex(token,
                 PHILATELIST_SESSION_TOKEN_HEX_BYTES,
                 raw,
                 sizeof(raw));
  return token;
}

static gboolean
sqlite_lookup_admin_id(PhilatelistDb *db,
                       const gchar *username,
                       gint64 *admin_id,
                       GError **error)
{
  sqlite3_stmt *stmt = NULL;
  int rc = SQLITE_ERROR;

  *admin_id = 0;

  rc = sqlite3_prepare_v2(db->handle.sqlite,
                          "SELECT id FROM admin_users WHERE username = ? LIMIT 1",
                          -1,
                          &stmt,
                          NULL);
  if (rc != SQLITE_OK) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to prepare sqlite admin id lookup");
    return FALSE;
  }

  sqlite3_bind_text(stmt, 1, username, -1, SQLITE_TRANSIENT);
  rc = sqlite3_step(stmt);
  if (rc == SQLITE_ROW) {
    *admin_id = sqlite3_column_int64(stmt, 0);
  } else if (rc != SQLITE_DONE) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to fetch sqlite admin id");
    sqlite3_finalize(stmt);
    return FALSE;
  }

  sqlite3_finalize(stmt);
  return TRUE;
}

static gboolean
sqlite_insert_session(PhilatelistDb *db,
                      gint64 admin_id,
                      const gchar *session_token,
                      GError **error)
{
  sqlite3_stmt *stmt = NULL;
  int rc = SQLITE_ERROR;

  rc = sqlite3_prepare_v2(db->handle.sqlite,
                          "INSERT INTO admin_sessions(admin_user_id, session_token, expires_at) "
                          "VALUES (?, ?, datetime('now', '+1 day'))",
                          -1,
                          &stmt,
                          NULL);
  if (rc != SQLITE_OK) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to prepare sqlite session insert");
    return FALSE;
  }

  sqlite3_bind_int64(stmt, 1, admin_id);
  sqlite3_bind_text(stmt, 2, session_token, -1, SQLITE_TRANSIENT);
  rc = sqlite3_step(stmt);
  if (rc != SQLITE_DONE) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to insert sqlite session");
    sqlite3_finalize(stmt);
    return FALSE;
  }

  sqlite3_finalize(stmt);
  return TRUE;
}

static gboolean
sqlite_validate_session(PhilatelistDb *db,
                        const gchar *session_token,
                        gchar **username,
                        GError **error)
{
  sqlite3_stmt *stmt = NULL;
  int rc = SQLITE_ERROR;

  *username = NULL;

  rc = sqlite3_prepare_v2(db->handle.sqlite,
                          "SELECT admin_users.username "
                          "FROM admin_sessions "
                          "JOIN admin_users ON admin_users.id = admin_sessions.admin_user_id "
                          "WHERE admin_sessions.session_token = ? "
                          "AND admin_sessions.expires_at > CURRENT_TIMESTAMP "
                          "LIMIT 1",
                          -1,
                          &stmt,
                          NULL);
  if (rc != SQLITE_OK) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to prepare sqlite session validation");
    return FALSE;
  }

  sqlite3_bind_text(stmt, 1, session_token, -1, SQLITE_TRANSIENT);
  rc = sqlite3_step(stmt);
  if (rc == SQLITE_ROW) {
    const gchar *value = (const gchar *) sqlite3_column_text(stmt, 0);
    *username = g_strdup(value != NULL ? value : "");
  } else if (rc != SQLITE_DONE) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to validate sqlite session");
    sqlite3_finalize(stmt);
    return FALSE;
  }

  sqlite3_finalize(stmt);
  return TRUE;
}

static gboolean
mariadb_lookup_admin_id(PhilatelistDb *db,
                        const gchar *username,
                        gint64 *admin_id,
                        GError **error)
{
  MYSQL_STMT *stmt = mysql_stmt_init(db->handle.mariadb);
  MYSQL_BIND params[1];
  MYSQL_BIND results[1];
  unsigned long username_length = (unsigned long) strlen(username);
  my_ulonglong id_value = 0;
  int fetch_rc = 0;

  *admin_id = 0;

  if (stmt == NULL) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to initialize mariadb admin id lookup");
    return FALSE;
  }

  memset(params, 0, sizeof(params));
  memset(results, 0, sizeof(results));
  if (mysql_stmt_prepare(stmt,
                         "SELECT id FROM admin_users WHERE username = ? LIMIT 1",
                         (unsigned long) strlen("SELECT id FROM admin_users WHERE username = ? LIMIT 1")) != 0) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to prepare mariadb admin id lookup: %s",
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
                "failed to execute mariadb admin id lookup: %s",
                mysql_stmt_error(stmt));
    mysql_stmt_close(stmt);
    return FALSE;
  }

  results[0].buffer_type = MYSQL_TYPE_LONGLONG;
  results[0].buffer = &id_value;
  results[0].is_unsigned = 1;
  if (mysql_stmt_bind_result(stmt, results) != 0) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to bind mariadb admin id result: %s",
                mysql_stmt_error(stmt));
    mysql_stmt_close(stmt);
    return FALSE;
  }

  fetch_rc = mysql_stmt_fetch(stmt);
  if (fetch_rc == 0) {
    *admin_id = (gint64) id_value;
  } else if (fetch_rc != MYSQL_NO_DATA) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to fetch mariadb admin id: %s",
                mysql_stmt_error(stmt));
    mysql_stmt_close(stmt);
    return FALSE;
  }

  mysql_stmt_close(stmt);
  return TRUE;
}

static gboolean
mariadb_insert_session(PhilatelistDb *db,
                       gint64 admin_id,
                       const gchar *session_token,
                       GError **error)
{
  MYSQL_STMT *stmt = mysql_stmt_init(db->handle.mariadb);
  MYSQL_BIND params[2];
  my_ulonglong id_value = (my_ulonglong) admin_id;
  unsigned long token_length = (unsigned long) strlen(session_token);

  if (stmt == NULL) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to initialize mariadb session insert");
    return FALSE;
  }

  memset(params, 0, sizeof(params));
  if (mysql_stmt_prepare(stmt,
                         "INSERT INTO admin_sessions(admin_user_id, session_token, expires_at) "
                         "VALUES (?, ?, DATE_ADD(UTC_TIMESTAMP(), INTERVAL 1 DAY))",
                         (unsigned long) strlen("INSERT INTO admin_sessions(admin_user_id, session_token, expires_at) "
                                                "VALUES (?, ?, DATE_ADD(UTC_TIMESTAMP(), INTERVAL 1 DAY))")) != 0) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to prepare mariadb session insert: %s",
                mysql_stmt_error(stmt));
    mysql_stmt_close(stmt);
    return FALSE;
  }

  params[0].buffer_type = MYSQL_TYPE_LONGLONG;
  params[0].buffer = &id_value;
  params[0].is_unsigned = 1;
  params[1].buffer_type = MYSQL_TYPE_STRING;
  params[1].buffer = (char *) session_token;
  params[1].buffer_length = token_length;
  params[1].length = &token_length;

  if (mysql_stmt_bind_param(stmt, params) != 0 || mysql_stmt_execute(stmt) != 0) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to insert mariadb session: %s",
                mysql_stmt_error(stmt));
    mysql_stmt_close(stmt);
    return FALSE;
  }

  mysql_stmt_close(stmt);
  return TRUE;
}

static gboolean
mariadb_validate_session(PhilatelistDb *db,
                         const gchar *session_token,
                         gchar **username,
                         GError **error)
{
  MYSQL_STMT *stmt = mysql_stmt_init(db->handle.mariadb);
  MYSQL_BIND params[1];
  MYSQL_BIND results[1];
  unsigned long token_length = (unsigned long) strlen(session_token);
  gchar username_buffer[256];
  unsigned long username_length = 0;
  my_bool is_null = 0;
  int fetch_rc = 0;

  *username = NULL;

  if (stmt == NULL) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to initialize mariadb session validation");
    return FALSE;
  }

  memset(params, 0, sizeof(params));
  memset(results, 0, sizeof(results));
  memset(username_buffer, 0, sizeof(username_buffer));

  if (mysql_stmt_prepare(stmt,
                         "SELECT admin_users.username "
                         "FROM admin_sessions "
                         "JOIN admin_users ON admin_users.id = admin_sessions.admin_user_id "
                         "WHERE admin_sessions.session_token = ? "
                         "AND admin_sessions.expires_at > UTC_TIMESTAMP() "
                         "LIMIT 1",
                         (unsigned long) strlen("SELECT admin_users.username "
                                                "FROM admin_sessions "
                                                "JOIN admin_users ON admin_users.id = admin_sessions.admin_user_id "
                                                "WHERE admin_sessions.session_token = ? "
                                                "AND admin_sessions.expires_at > UTC_TIMESTAMP() "
                                                "LIMIT 1")) != 0) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to prepare mariadb session validation: %s",
                mysql_stmt_error(stmt));
    mysql_stmt_close(stmt);
    return FALSE;
  }

  params[0].buffer_type = MYSQL_TYPE_STRING;
  params[0].buffer = (char *) session_token;
  params[0].buffer_length = token_length;
  params[0].length = &token_length;
  if (mysql_stmt_bind_param(stmt, params) != 0 || mysql_stmt_execute(stmt) != 0) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to execute mariadb session validation: %s",
                mysql_stmt_error(stmt));
    mysql_stmt_close(stmt);
    return FALSE;
  }

  results[0].buffer_type = MYSQL_TYPE_STRING;
  results[0].buffer = username_buffer;
  results[0].buffer_length = sizeof(username_buffer);
  results[0].length = &username_length;
  results[0].is_null = &is_null;
  if (mysql_stmt_bind_result(stmt, results) != 0) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to bind mariadb session validation result: %s",
                mysql_stmt_error(stmt));
    mysql_stmt_close(stmt);
    return FALSE;
  }

  fetch_rc = mysql_stmt_fetch(stmt);
  if (fetch_rc == 0 || fetch_rc == MYSQL_DATA_TRUNCATED) {
    username_buffer[MIN(username_length, sizeof(username_buffer) - 1)] = '\0';
    if (!is_null) {
      *username = g_strdup(username_buffer);
    }
  } else if (fetch_rc != MYSQL_NO_DATA) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to fetch mariadb session validation: %s",
                mysql_stmt_error(stmt));
    mysql_stmt_close(stmt);
    return FALSE;
  }

  mysql_stmt_close(stmt);
  return TRUE;
}

GQuark
philatelist_session_error_quark(void)
{
  return g_quark_from_static_string("philatelist-session-error");
}

gboolean
philatelist_session_create_for_admin(const PhilatelistConfig *config,
                                     const gchar *username,
                                     gchar **session_token,
                                     GError **error)
{
  PhilatelistDb *db = NULL;
  gchar *normalized_username = NULL;
  gchar *generated_token = NULL;
  gint64 admin_id = 0;
  gboolean ok = FALSE;

  g_return_val_if_fail(session_token != NULL, FALSE);
  *session_token = NULL;

  if (!normalize_username(username, &normalized_username, error)) {
    g_free(normalized_username);
    return FALSE;
  }

  generated_token = generate_session_token(error);
  if (generated_token == NULL) {
    g_free(normalized_username);
    return FALSE;
  }

  db = philatelist_db_open(config, error);
  if (db == NULL) {
    g_free(normalized_username);
    g_free(generated_token);
    return FALSE;
  }

  if (db->backend == PHILATELIST_DB_BACKEND_SQLITE) {
    ok = sqlite_lookup_admin_id(db, normalized_username, &admin_id, error) &&
         admin_id != 0 &&
         sqlite_insert_session(db, admin_id, generated_token, error);
  } else {
    ok = mariadb_lookup_admin_id(db, normalized_username, &admin_id, error) &&
         admin_id != 0 &&
         mariadb_insert_session(db, admin_id, generated_token, error);
  }

  if (ok) {
    *session_token = g_strdup(generated_token);
  }

  philatelist_db_close(db);
  g_free(normalized_username);
  g_free(generated_token);
  return ok;
}

gboolean
philatelist_session_validate(const PhilatelistConfig *config,
                             const gchar *session_token,
                             gchar **username,
                             GError **error)
{
  PhilatelistDb *db = NULL;
  gboolean ok = FALSE;

  g_return_val_if_fail(username != NULL, FALSE);
  *username = NULL;

  if (!validate_token_format(session_token, error)) {
    return FALSE;
  }

  db = philatelist_db_open(config, error);
  if (db == NULL) {
    return FALSE;
  }

  if (db->backend == PHILATELIST_DB_BACKEND_SQLITE) {
    ok = sqlite_validate_session(db, session_token, username, error);
  } else {
    ok = mariadb_validate_session(db, session_token, username, error);
  }

  philatelist_db_close(db);
  return ok;
}
