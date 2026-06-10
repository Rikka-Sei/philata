#include "philatelist/share.h"

#include <sodium.h>

#include "philatelist/auth.h"
#include "philatelist/collection.h"
#include "philatelist/orm.h"
#include "share_repo.h"

#define PHILATELIST_SHARE_TOKEN_BYTES 24
#define PHILATELIST_SHARE_TOKEN_HEX_BYTES ((PHILATELIST_SHARE_TOKEN_BYTES * 2) + 1)

static gboolean
ensure_sodium_ready(GError **error)
{
  if (sodium_init() < 0) {
    g_set_error(error,
                PHILATELIST_SHARE_ERROR,
                PHILATELIST_SHARE_ERROR_HASH_FAILED,
                "failed to initialize share token backend");
    return FALSE;
  }
  return TRUE;
}

static gboolean
validate_token_format(const gchar *share_token,
                      GError **error)
{
  if (share_token == NULL || share_token[0] == '\0' ||
      strlen(share_token) >= PHILATELIST_SHARE_TOKEN_HEX_BYTES) {
    g_set_error(error,
                PHILATELIST_SHARE_ERROR,
                PHILATELIST_SHARE_ERROR_INVALID_TOKEN,
                "invalid share token");
    return FALSE;
  }
  for (const gchar *cursor = share_token; *cursor != '\0'; cursor++) {
    if (!g_ascii_isxdigit(*cursor)) {
      g_set_error(error,
                  PHILATELIST_SHARE_ERROR,
                  PHILATELIST_SHARE_ERROR_INVALID_TOKEN,
                  "invalid share token");
      return FALSE;
    }
  }
  return TRUE;
}

static gchar *
generate_share_token(GError **error)
{
  unsigned char raw[PHILATELIST_SHARE_TOKEN_BYTES];
  gchar *token = NULL;

  if (!ensure_sodium_ready(error)) {
    return NULL;
  }

  randombytes_buf(raw, sizeof(raw));
  token = g_malloc0(PHILATELIST_SHARE_TOKEN_HEX_BYTES);
  sodium_bin2hex(token,
                 PHILATELIST_SHARE_TOKEN_HEX_BYTES,
                 raw,
                 sizeof(raw));
  return token;
}

GQuark
philatelist_share_error_quark(void)
{
  return g_quark_from_static_string("philatelist-share-error");
}

gboolean
philatelist_share_create_collection_link(const PhilatelistConfig *config,
                                         gint64 collection_id,
                                         const gchar *password,
                                         const gchar *expires_at,
                                         gchar **share_token,
                                         GError **error)
{
  PhilatelistCollection *collection = NULL;
  PhilatelistOrm *orm = NULL;
  gchar *generated_token = NULL;
  gchar *password_hash = NULL;

  g_return_val_if_fail(share_token != NULL, FALSE);
  *share_token = NULL;

  if (!philatelist_collection_get_by_id(config, collection_id, &collection, error)) {
    return FALSE;
  }
  if (collection == NULL) {
    g_set_error(error,
                PHILATELIST_SHARE_ERROR,
                PHILATELIST_SHARE_ERROR_COLLECTION_NOT_FOUND,
                "collection does not exist");
    return FALSE;
  }

  generated_token = generate_share_token(error);
  if (generated_token == NULL ||
      !philatelist_auth_hash_password(password, &password_hash, error)) {
    philatelist_collection_free(collection);
    g_free(generated_token);
    g_free(password_hash);
    return FALSE;
  }

  orm = philatelist_orm_open(config, error);
  if (orm == NULL) {
    philatelist_collection_free(collection);
    g_free(generated_token);
    g_free(password_hash);
    return FALSE;
  }

  if (!philatelist_share_repo_create(orm, collection_id, generated_token,
                                     password_hash, expires_at, error)) {
    philatelist_orm_close(orm);
    philatelist_collection_free(collection);
    g_free(generated_token);
    g_free(password_hash);
    return FALSE;
  }

  philatelist_orm_close(orm);
  philatelist_collection_free(collection);
  g_free(password_hash);

  *share_token = generated_token;
  return TRUE;
}

gboolean
philatelist_share_lookup_collection_id(const PhilatelistConfig *config,
                                       const gchar *share_token,
                                       gint64 *collection_id,
                                       GError **error)
{
  PhilatelistOrm *orm = NULL;
  PhilatelistShareRepoRow row = { 0 };
  gboolean found = FALSE;

  g_return_val_if_fail(collection_id != NULL, FALSE);
  *collection_id = 0;

  if (!validate_token_format(share_token, error)) {
    return FALSE;
  }

  orm = philatelist_orm_open(config, error);
  if (orm == NULL) {
    return FALSE;
  }

  if (!philatelist_share_repo_lookup(orm, share_token, &row, &found, error)) {
    philatelist_orm_close(orm);
    return FALSE;
  }
  philatelist_orm_close(orm);

  if (found) {
    *collection_id = row.collection_id;
  }
  philatelist_share_repo_row_clear(&row);
  return TRUE;
}

gboolean
philatelist_share_authenticate_collection_link(const PhilatelistConfig *config,
                                               const gchar *share_token,
                                               const gchar *password,
                                               gboolean *authenticated,
                                               gint64 *collection_id,
                                               GError **error)
{
  PhilatelistOrm *orm = NULL;
  PhilatelistShareRepoRow row = { 0 };
  gboolean found = FALSE;

  g_return_val_if_fail(authenticated != NULL, FALSE);
  *authenticated = FALSE;
  if (collection_id != NULL) {
    *collection_id = 0;
  }

  if (!validate_token_format(share_token, error)) {
    return FALSE;
  }

  orm = philatelist_orm_open(config, error);
  if (orm == NULL) {
    return FALSE;
  }

  if (!philatelist_share_repo_lookup(orm, share_token, &row, &found, error)) {
    philatelist_orm_close(orm);
    return FALSE;
  }
  philatelist_orm_close(orm);

  if (collection_id != NULL && found) {
    *collection_id = row.collection_id;
  }
  if (row.collection_id != 0 && row.password_hash != NULL) {
    *authenticated = philatelist_auth_verify_password(password, row.password_hash);
  }

  philatelist_share_repo_row_clear(&row);
  return TRUE;
}
