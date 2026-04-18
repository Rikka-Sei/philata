#include "philatelist/auth.h"

#include <sodium.h>

#include "philatelist/input.h"
#include "philatelist/orm.h"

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
auth_lookup_password_hash(PhilatelistOrm *orm,
                          const gchar *username,
                          gchar **password_hash,
                          GError **error)
{
  GdaStatement *stmt = NULL;
  GdaSet *params = NULL;
  GdaDataModel *model = NULL;
  const GValue *value = NULL;

  *password_hash = NULL;

  stmt = philatelist_orm_parse_statement(orm,
                                         "SELECT password_hash FROM admin_users WHERE username = ##username::gchararray LIMIT 1",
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
      *password_hash = g_strdup(g_value_get_string(value));
    }
  }

  g_object_unref(model);
  return error == NULL || *error == NULL;
}

static GPtrArray *
auth_list_admins_with_orm(PhilatelistOrm *orm,
                          GError **error)
{
  GPtrArray *usernames = g_ptr_array_new_with_free_func(g_free);
  GdaDataModel *model = philatelist_orm_execute_select(orm,
                                                       "SELECT username FROM admin_users ORDER BY username ASC",
                                                       error);

  if (model == NULL) {
    g_ptr_array_unref(usernames);
    return NULL;
  }

  for (gint row = 0; row < gda_data_model_get_n_rows(model); row++) {
    const GValue *value = gda_data_model_get_value_at(model, 0, row, error);
    if (value == NULL) {
      g_object_unref(model);
      g_ptr_array_unref(usernames);
      return NULL;
    }
    g_ptr_array_add(usernames, g_strdup(g_value_get_string(value)));
  }

  g_object_unref(model);
  return usernames;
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
  PhilatelistOrm *orm = NULL;
  gchar *normalized_username = NULL;
  gchar *password_hash = NULL;
  gchar *existing_hash = NULL;
  GdaStatement *stmt = NULL;
  GdaSet *params = NULL;
  gboolean ok = FALSE;

  if (!normalize_username(username, &normalized_username, error) ||
      !philatelist_auth_hash_password(password, &password_hash, error)) {
    g_free(normalized_username);
    g_free(password_hash);
    return FALSE;
  }

  orm = philatelist_orm_open(config, error);
  if (orm == NULL) {
    g_free(normalized_username);
    g_free(password_hash);
    return FALSE;
  }

  if (!auth_lookup_password_hash(orm, normalized_username, &existing_hash, error)) {
    philatelist_orm_close(orm);
    g_free(normalized_username);
    g_free(password_hash);
    g_free(existing_hash);
    return FALSE;
  }

  if (existing_hash != NULL) {
    g_set_error(error,
                PHILATELIST_AUTH_ERROR,
                PHILATELIST_AUTH_ERROR_ALREADY_EXISTS,
                "admin user already exists: %s",
                normalized_username);
    philatelist_orm_close(orm);
    g_free(normalized_username);
    g_free(password_hash);
    g_free(existing_hash);
    return FALSE;
  }

  stmt = philatelist_orm_parse_statement(orm,
                                         "INSERT INTO admin_users(username, password_hash) "
                                         "VALUES (##username::gchararray, ##password_hash::gchararray)",
                                         &params,
                                         error);
  if (stmt != NULL &&
      gda_set_set_holder_value(params, error, "username", normalized_username, NULL) &&
      gda_set_set_holder_value(params, error, "password_hash", password_hash, NULL) &&
      philatelist_orm_statement_execute_non_select(orm, stmt, params, error) == 1) {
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
  g_free(password_hash);
  g_free(existing_hash);
  return ok;
}

GPtrArray *
philatelist_auth_list_admin_usernames(const PhilatelistConfig *config,
                                      GError **error)
{
  PhilatelistOrm *orm = philatelist_orm_open(config, error);
  GPtrArray *result = NULL;

  if (orm == NULL) {
    return NULL;
  }

  result = auth_list_admins_with_orm(orm, error);
  philatelist_orm_close(orm);
  return result;
}

gboolean
philatelist_auth_set_admin_password(const PhilatelistConfig *config,
                                    const gchar *username,
                                    const gchar *password,
                                    gboolean *updated,
                                    GError **error)
{
  PhilatelistOrm *orm = NULL;
  gchar *normalized_username = NULL;
  gchar *password_hash = NULL;
  GdaStatement *stmt = NULL;
  GdaSet *params = NULL;
  gint changed = 0;

  g_return_val_if_fail(updated != NULL, FALSE);
  *updated = FALSE;

  if (!normalize_username(username, &normalized_username, error) ||
      !philatelist_auth_hash_password(password, &password_hash, error)) {
    g_free(normalized_username);
    g_free(password_hash);
    return FALSE;
  }

  orm = philatelist_orm_open(config, error);
  if (orm == NULL) {
    g_free(normalized_username);
    g_free(password_hash);
    return FALSE;
  }

  stmt = philatelist_orm_parse_statement(orm,
                                         "UPDATE admin_users SET password_hash = ##password_hash::gchararray "
                                         "WHERE username = ##username::gchararray",
                                         &params,
                                         error);
  if (stmt != NULL &&
      gda_set_set_holder_value(params, error, "password_hash", password_hash, NULL) &&
      gda_set_set_holder_value(params, error, "username", normalized_username, NULL)) {
    changed = philatelist_orm_statement_execute_non_select(orm, stmt, params, error);
  }

  if (params != NULL) {
    g_object_unref(params);
  }
  if (stmt != NULL) {
    g_object_unref(stmt);
  }
  philatelist_orm_close(orm);
  g_free(normalized_username);
  g_free(password_hash);

  /* 这里我们只关心“是否执行成功”，更新 0 行表示用户不存在，不算数据库错误。 */
  if (!philatelist_orm_non_select_succeeded(changed)) {
    return FALSE;
  }

  *updated = changed > 0;
  return TRUE;
}

gboolean
philatelist_auth_delete_admin(const PhilatelistConfig *config,
                              const gchar *username,
                              gboolean *deleted,
                              GError **error)
{
  PhilatelistOrm *orm = NULL;
  gchar *normalized_username = NULL;
  GdaStatement *stmt = NULL;
  GdaSet *params = NULL;
  gint changed = 0;

  g_return_val_if_fail(deleted != NULL, FALSE);
  *deleted = FALSE;

  if (!normalize_username(username, &normalized_username, error)) {
    g_free(normalized_username);
    return FALSE;
  }

  orm = philatelist_orm_open(config, error);
  if (orm == NULL) {
    g_free(normalized_username);
    return FALSE;
  }

  stmt = philatelist_orm_parse_statement(orm,
                                         "DELETE FROM admin_users WHERE username = ##username::gchararray",
                                         &params,
                                         error);
  if (stmt != NULL &&
      gda_set_set_holder_value(params, error, "username", normalized_username, NULL)) {
    changed = philatelist_orm_statement_execute_non_select(orm, stmt, params, error);
  }

  if (params != NULL) {
    g_object_unref(params);
  }
  if (stmt != NULL) {
    g_object_unref(stmt);
  }
  philatelist_orm_close(orm);
  g_free(normalized_username);

  /* 删除 0 行同样是合法结果，只有 provider 明确报错才视为失败。 */
  if (!philatelist_orm_non_select_succeeded(changed)) {
    return FALSE;
  }

  *deleted = changed > 0;
  return TRUE;
}

gboolean
philatelist_auth_authenticate_admin(const PhilatelistConfig *config,
                                    const gchar *username,
                                    const gchar *password,
                                    gboolean *authenticated,
                                    GError **error)
{
  PhilatelistOrm *orm = NULL;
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

  orm = philatelist_orm_open(config, error);
  if (orm == NULL) {
    g_free(normalized_username);
    return FALSE;
  }

  ok = auth_lookup_password_hash(orm, normalized_username, &password_hash, error);
  if (ok && password_hash != NULL) {
    *authenticated = philatelist_auth_verify_password(password, password_hash);
  }

  philatelist_orm_close(orm);
  g_free(password_hash);
  g_free(normalized_username);
  return ok;
}
