#include "philatelist/session.h"

#include <sodium.h>

#include "philatelist/input.h"
#include "philatelist/orm.h"
#include "session_repo.h"

#define PHILATELIST_SESSION_TOKEN_BYTES 32
#define PHILATELIST_SESSION_TOKEN_HEX_BYTES ((PHILATELIST_SESSION_TOKEN_BYTES * 2) + 1)
#define PHILATELIST_SESSION_TOKEN_SEPARATOR "."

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
combine_session_and_csrf_tokens(const gchar *session_token,
                               const gchar *csrf_token)
{
  return g_strconcat(session_token, PHILATELIST_SESSION_TOKEN_SEPARATOR, csrf_token, NULL);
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
  gchar *generated_csrf_token = NULL;
  gchar *expires_at = NULL;
  gint64 admin_id = 0;
  gboolean admin_found = FALSE;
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

  generated_csrf_token = generate_session_token(error);
  if (generated_csrf_token == NULL) {
    g_free(normalized_username);
    g_free(generated_token);
    return FALSE;
  }

  orm = philatelist_orm_open(config, error);
  if (orm == NULL) {
    g_free(normalized_username);
    g_free(generated_token);
    return FALSE;
  }

  if (!philatelist_session_repo_lookup_admin_id(orm, normalized_username,
                                                &admin_id, &admin_found, error) ||
      !admin_found) {
    philatelist_orm_close(orm);
    g_free(normalized_username);
    g_free(generated_token);
    return FALSE;
  }

  expires_at = timestamp_plus_one_day();
  ok = philatelist_session_repo_create(orm, admin_id, generated_token,
                                       expires_at, error);
  if (ok) {
    *session_token = combine_session_and_csrf_tokens(generated_token,
                                                    generated_csrf_token);
  }

  philatelist_orm_close(orm);
  g_free(normalized_username);
  g_free(generated_token);
  g_free(generated_csrf_token);
  g_free(expires_at);
  return ok;
}

gboolean
philatelist_session_split_cookie_value(const gchar *cookie_value,
                                     gchar **session_token,
                                     gchar **csrf_token,
                                     GError **error)
{
  const gchar *separator = NULL;
  gchar *derived_session_token = NULL;
  gchar *derived_csrf_token = NULL;

  g_return_val_if_fail(session_token != NULL, FALSE);
  g_return_val_if_fail(csrf_token != NULL, FALSE);

  *session_token = NULL;
  *csrf_token = NULL;

  if (cookie_value == NULL || cookie_value[0] == '\0') {
    g_set_error(error,
                PHILATELIST_SESSION_ERROR,
                PHILATELIST_SESSION_ERROR_INVALID_TOKEN,
                "invalid session token");
    return FALSE;
  }

  separator = g_strstr_len(cookie_value, -1, PHILATELIST_SESSION_TOKEN_SEPARATOR);
  if (separator == NULL) {
    if (!validate_token_format(cookie_value, error)) {
      return FALSE;
    }

    *session_token = g_strdup(cookie_value);
    *csrf_token = NULL;
    return TRUE;
  }

  derived_session_token = g_strndup(cookie_value,
                                   (gsize) (separator - cookie_value));
  derived_csrf_token = g_strdup(separator + 1);

  if (derived_session_token == NULL ||
      derived_csrf_token == NULL ||
      derived_session_token[0] == '\0' ||
      derived_csrf_token[0] == '\0' ||
      g_strstr_len(derived_csrf_token,
                   -1,
                   PHILATELIST_SESSION_TOKEN_SEPARATOR) != NULL ||
      !validate_token_format(derived_session_token, error) ||
      !validate_token_format(derived_csrf_token, error)) {
    g_clear_error(error);
    g_set_error(error,
                PHILATELIST_SESSION_ERROR,
                PHILATELIST_SESSION_ERROR_INVALID_TOKEN,
                "invalid session token");
    g_free(derived_session_token);
    g_free(derived_csrf_token);
    return FALSE;
  }

  *session_token = derived_session_token;
  *csrf_token = derived_csrf_token;
  return TRUE;
}

gboolean
philatelist_session_validate(const PhilatelistConfig *config,
                             const gchar *session_token,
                             gchar **username,
                             GError **error)
{
  PhilatelistOrm *orm = NULL;
  gchar *db_username = NULL;
  gchar *db_expires_at = NULL;
  GDateTime *now = NULL;
  GDateTime *expires_at = NULL;
  gboolean ok = FALSE;
  gchar *cookie_session_token = NULL;
  gchar *cookie_csrf_token = NULL;

  g_return_val_if_fail(username != NULL, FALSE);
  *username = NULL;

  if (!philatelist_session_split_cookie_value(session_token,
                                             &cookie_session_token,
                                             &cookie_csrf_token,
                                             error)) {
    g_free(cookie_csrf_token);
    return FALSE;
  }
  g_free(cookie_csrf_token);

  orm = philatelist_orm_open(config, error);
  if (orm == NULL) {
    g_free(cookie_session_token);
    return FALSE;
  }

  ok = philatelist_session_repo_lookup(orm,
                                       cookie_session_token,
                                       &db_username, &db_expires_at, error);
  philatelist_orm_close(orm);
  g_free(cookie_session_token);

  if (!ok) {
    return FALSE;
  }

  if (db_username == NULL || db_expires_at == NULL) {
    g_free(db_username);
    g_free(db_expires_at);
    return TRUE;
  }

  expires_at = parse_timestamp_value(db_expires_at);
  now = g_date_time_new_now_utc();
  if (expires_at != NULL && g_date_time_compare(expires_at, now) > 0) {
    *username = db_username;
    db_username = NULL;
  }

  if (now != NULL) {
    g_date_time_unref(now);
  }
  if (expires_at != NULL) {
    g_date_time_unref(expires_at);
  }
  g_free(db_username);
  g_free(db_expires_at);
  return TRUE;
}

gboolean
philatelist_session_revoke(const PhilatelistConfig *config,
                           const gchar *session_token,
                           GError **error)
{
  PhilatelistOrm *orm = NULL;
  gint changed = -1;
  gchar *cookie_session_token = NULL;
  gchar *cookie_csrf_token = NULL;

  if (!philatelist_session_split_cookie_value(session_token,
                                             &cookie_session_token,
                                             &cookie_csrf_token,
                                             error)) {
    g_free(cookie_csrf_token);
    return FALSE;
  }
  g_free(cookie_csrf_token);

  orm = philatelist_orm_open(config, error);
  if (orm == NULL) {
    g_free(cookie_session_token);
    return FALSE;
  }

  changed = philatelist_session_repo_revoke(orm, cookie_session_token, error);
  philatelist_orm_close(orm);
  g_free(cookie_session_token);

  return philatelist_orm_non_select_succeeded(changed);
}
