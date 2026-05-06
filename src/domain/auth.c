#include "philatelist/auth.h"

#include <sodium.h>

#include "auth_repo.h"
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

  if (!philatelist_auth_repo_lookup_password_hash(orm, normalized_username,
                                                  &existing_hash, error)) {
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

  if (!philatelist_auth_repo_create_admin(orm, normalized_username,
                                          password_hash, error)) {
    philatelist_orm_close(orm);
    g_free(normalized_username);
    g_free(password_hash);
    g_free(existing_hash);
    return FALSE;
  }

  ok = TRUE;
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

  result = philatelist_auth_repo_list_admin_usernames(orm, error);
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

  changed = philatelist_auth_repo_set_password_hash(orm, normalized_username,
                                                    password_hash, error);
  philatelist_orm_close(orm);
  g_free(normalized_username);
  g_free(password_hash);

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

  changed = philatelist_auth_repo_delete_admin(orm, normalized_username, error);
  philatelist_orm_close(orm);
  g_free(normalized_username);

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

  ok = philatelist_auth_repo_lookup_password_hash(orm, normalized_username, &password_hash, error);
  if (ok && password_hash != NULL) {
    *authenticated = philatelist_auth_verify_password(password, password_hash);
  }

  philatelist_orm_close(orm);
  g_free(password_hash);
  g_free(normalized_username);
  return ok;
}
