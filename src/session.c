#include "philatelist/session.h"

#include <sodium.h>

#include "philatelist/input.h"
#include "philatelist/orm.h"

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

static gint64
value_as_int64(const GValue *value)
{
  if (G_VALUE_HOLDS_INT64(value)) {
    return g_value_get_int64(value);
  }
  if (G_VALUE_HOLDS_INT(value)) {
    return (gint64) g_value_get_int(value);
  }
  if (G_VALUE_HOLDS_UINT(value)) {
    return (gint64) g_value_get_uint(value);
  }
  if (G_VALUE_HOLDS_UINT64(value)) {
    return (gint64) g_value_get_uint64(value);
  }
  if (G_VALUE_HOLDS_LONG(value)) {
    return (gint64) g_value_get_long(value);
  }
  if (G_VALUE_HOLDS_ULONG(value)) {
    return (gint64) g_value_get_ulong(value);
  }

  return 0;
}

static gboolean
lookup_admin_id(PhilatelistOrm *orm,
                const gchar *username,
                gint64 *admin_id,
                GError **error)
{
  GdaStatement *stmt = NULL;
  GdaSet *params = NULL;
  GdaDataModel *model = NULL;
  const GValue *value = NULL;

  *admin_id = 0;

  stmt = philatelist_orm_parse_statement(orm,
                                         "SELECT id FROM admin_users WHERE username = ##username::gchararray LIMIT 1",
                                         &params,
                                         error);
  if (stmt == NULL) {
    return FALSE;
  }

  if (!gda_set_set_holder_value(params, error, "username", username, NULL)) {
    g_object_unref(params);
    g_object_unref(stmt);
    return FALSE;
  }

  model = philatelist_orm_statement_execute_select(orm, stmt, params, error);
  g_object_unref(params);
  g_object_unref(stmt);
  if (model == NULL) {
    return FALSE;
  }

  if (gda_data_model_get_n_rows(model) > 0) {
    value = gda_data_model_get_value_at(model, 0, 0, error);
    if (value != NULL) {
      *admin_id = value_as_int64(value);
    }
  }

  g_object_unref(model);
  return error == NULL || *error == NULL;
}

static gchar *
timestamp_plus_one_day(void)
{
  GDateTime *now = g_date_time_new_now_utc();
  GDateTime *future = g_date_time_add_days(now, 1);
  gchar *text = g_date_time_format(future, "%Y-%m-%dT%H:%M:%SZ");

  g_date_time_unref(future);
  g_date_time_unref(now);
  return text;
}

static GDateTime *
parse_timestamp_value(const gchar *text)
{
  if (text == NULL) {
    return NULL;
  }

  if (strchr(text, 'T') != NULL) {
    return g_date_time_new_from_iso8601(text, NULL);
  }

  return NULL;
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
  PhilatelistOrm *orm = NULL;
  gchar *normalized_username = NULL;
  gchar *generated_token = NULL;
  gchar *expires_at = NULL;
  gint64 admin_id = 0;
  GdaStatement *stmt = NULL;
  GdaSet *params = NULL;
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

  orm = philatelist_orm_open(config, error);
  if (orm == NULL) {
    g_free(normalized_username);
    g_free(generated_token);
    return FALSE;
  }

  if (!lookup_admin_id(orm, normalized_username, &admin_id, error) || admin_id == 0) {
    philatelist_orm_close(orm);
    g_free(normalized_username);
    g_free(generated_token);
    return FALSE;
  }

  expires_at = timestamp_plus_one_day();
  stmt = philatelist_orm_parse_statement(orm,
                                         "INSERT INTO admin_sessions(admin_user_id, session_token, expires_at) "
                                         "VALUES (##admin_id::gint64, ##session_token::gchararray, ##expires_at::gchararray)",
                                         &params,
                                         error);
  if (stmt != NULL &&
      gda_set_set_holder_value(params, error, "admin_id", admin_id, NULL) &&
      gda_set_set_holder_value(params, error, "session_token", generated_token, NULL) &&
      gda_set_set_holder_value(params, error, "expires_at", expires_at, NULL) &&
      philatelist_orm_statement_execute_non_select(orm, stmt, params, error) == 1) {
    *session_token = g_strdup(generated_token);
    ok = TRUE;
  }

  if (params != NULL) {
    g_object_unref(params);
  }
  if (stmt != NULL) {
    g_object_unref(stmt);
  }
  philatelist_orm_close(orm);
  g_free(normalized_username);
  g_free(generated_token);
  g_free(expires_at);
  return ok;
}

gboolean
philatelist_session_validate(const PhilatelistConfig *config,
                             const gchar *session_token,
                             gchar **username,
                             GError **error)
{
  PhilatelistOrm *orm = NULL;
  GdaStatement *stmt = NULL;
  GdaSet *params = NULL;
  GdaDataModel *model = NULL;
  const GValue *username_value = NULL;
  const GValue *expires_value = NULL;
  GDateTime *now = NULL;
  GDateTime *expires_at = NULL;
  gboolean ok = FALSE;

  g_return_val_if_fail(username != NULL, FALSE);
  *username = NULL;

  if (!validate_token_format(session_token, error)) {
    return FALSE;
  }

  orm = philatelist_orm_open(config, error);
  if (orm == NULL) {
    return FALSE;
  }

  stmt = philatelist_orm_parse_statement(orm,
                                         "SELECT admin_users.username, admin_sessions.expires_at "
                                         "FROM admin_sessions "
                                         "JOIN admin_users ON admin_users.id = admin_sessions.admin_user_id "
                                         "WHERE admin_sessions.session_token = ##session_token::gchararray "
                                         "LIMIT 1",
                                         &params,
                                         error);
  if (stmt == NULL) {
    philatelist_orm_close(orm);
    return FALSE;
  }

  if (!gda_set_set_holder_value(params, error, "session_token", session_token, NULL)) {
    g_object_unref(params);
    g_object_unref(stmt);
    philatelist_orm_close(orm);
    return FALSE;
  }

  model = philatelist_orm_statement_execute_select(orm, stmt, params, error);
  g_object_unref(params);
  g_object_unref(stmt);
  if (model == NULL) {
    philatelist_orm_close(orm);
    return FALSE;
  }

  if (gda_data_model_get_n_rows(model) > 0) {
    username_value = gda_data_model_get_value_at(model, 0, 0, error);
    expires_value = gda_data_model_get_value_at(model, 1, 0, error);
    if (username_value != NULL && expires_value != NULL) {
      expires_at = parse_timestamp_value(g_value_get_string(expires_value));
      now = g_date_time_new_now_utc();
      if (expires_at != NULL && g_date_time_compare(expires_at, now) > 0) {
        *username = g_strdup(g_value_get_string(username_value));
      }
    }
  }

  ok = error == NULL || *error == NULL;
  if (now != NULL) {
    g_date_time_unref(now);
  }
  if (expires_at != NULL) {
    g_date_time_unref(expires_at);
  }
  g_object_unref(model);
  philatelist_orm_close(orm);
  return ok;
}

gboolean
philatelist_session_revoke(const PhilatelistConfig *config,
                           const gchar *session_token,
                           GError **error)
{
  PhilatelistOrm *orm = NULL;
  GdaStatement *stmt = NULL;
  GdaSet *params = NULL;
  gint changed = -1;

  if (!validate_token_format(session_token, error)) {
    return FALSE;
  }

  orm = philatelist_orm_open(config, error);
  if (orm == NULL) {
    return FALSE;
  }

  /* 登出时即使 token 已经失效或不存在，也不应把它当作服务端错误。 */
  stmt = philatelist_orm_parse_statement(orm,
                                         "DELETE FROM admin_sessions WHERE session_token = ##session_token::gchararray",
                                         &params,
                                         error);
  if (stmt != NULL &&
      gda_set_set_holder_value(params, error, "session_token", session_token, NULL)) {
    changed = philatelist_orm_statement_execute_non_select(orm, stmt, params, error);
  }

  if (params != NULL) {
    g_object_unref(params);
  }
  if (stmt != NULL) {
    g_object_unref(stmt);
  }
  philatelist_orm_close(orm);

  return philatelist_orm_non_select_succeeded(changed);
}
