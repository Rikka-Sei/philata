#include "philata/share.h"

#include <sodium.h>

#include "philata/auth.h"
#include "philata/collection.h"
#include "philata/orm.h"
#include "share_repo.h"

#define PHILATA_SHARE_TOKEN_BYTES 24
#define PHILATA_SHARE_TOKEN_HEX_BYTES ((PHILATA_SHARE_TOKEN_BYTES * 2) + 1)

static gboolean
ensure_sodium_ready(GError **error)
{
  if (sodium_init() < 0) {
    g_set_error(error,
                PHILATA_SHARE_ERROR,
                PHILATA_SHARE_ERROR_HASH_FAILED,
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
      strlen(share_token) >= PHILATA_SHARE_TOKEN_HEX_BYTES) {
    g_set_error(error,
                PHILATA_SHARE_ERROR,
                PHILATA_SHARE_ERROR_INVALID_TOKEN,
                "invalid share token");
    return FALSE;
  }
  for (const gchar *cursor = share_token; *cursor != '\0'; cursor++) {
    if (!g_ascii_isxdigit(*cursor)) {
      g_set_error(error,
                  PHILATA_SHARE_ERROR,
                  PHILATA_SHARE_ERROR_INVALID_TOKEN,
                  "invalid share token");
      return FALSE;
    }
  }
  return TRUE;
}

static gchar *
generate_share_token(GError **error)
{
  unsigned char raw[PHILATA_SHARE_TOKEN_BYTES];
  gchar *token = NULL;

  if (!ensure_sodium_ready(error)) {
    return NULL;
  }

  randombytes_buf(raw, sizeof(raw));
  token = g_malloc0(PHILATA_SHARE_TOKEN_HEX_BYTES);
  sodium_bin2hex(token,
                 PHILATA_SHARE_TOKEN_HEX_BYTES,
                 raw,
                 sizeof(raw));
  return token;
}

GQuark
philata_share_error_quark(void)
{
  return g_quark_from_static_string("philata-share-error");
}

gboolean
philata_share_create_collection_link(const PhilataConfig *config,
                                         gint64 collection_id,
                                         const gchar *password,
                                         const gchar *expires_at,
                                         gchar **share_token,
                                         GError **error)
{
  PhilataCollection *collection = NULL;
  PhilataOrm *orm = NULL;
  gchar *generated_token = NULL;
  gchar *password_hash = NULL;

  g_return_val_if_fail(share_token != NULL, FALSE);
  *share_token = NULL;

  if (!philata_collection_get_by_id(config, collection_id, &collection, error)) {
    return FALSE;
  }
  if (collection == NULL) {
    g_set_error(error,
                PHILATA_SHARE_ERROR,
                PHILATA_SHARE_ERROR_COLLECTION_NOT_FOUND,
                "collection does not exist");
    return FALSE;
  }

  generated_token = generate_share_token(error);
  if (generated_token == NULL ||
      !philata_auth_hash_password(password, &password_hash, error)) {
    philata_collection_free(collection);
    g_free(generated_token);
    g_free(password_hash);
    return FALSE;
  }

  orm = philata_orm_open(config, error);
  if (orm == NULL) {
    philata_collection_free(collection);
    g_free(generated_token);
    g_free(password_hash);
    return FALSE;
  }

  if (!philata_share_repo_create(orm, collection_id, generated_token,
                                     password_hash, expires_at, error)) {
    philata_orm_close(orm);
    philata_collection_free(collection);
    g_free(generated_token);
    g_free(password_hash);
    return FALSE;
  }

  philata_orm_close(orm);
  philata_collection_free(collection);
  g_free(password_hash);

  *share_token = generated_token;
  return TRUE;
}

gboolean
philata_share_lookup_collection_id(const PhilataConfig *config,
                                       const gchar *share_token,
                                       gint64 *collection_id,
                                       GError **error)
{
  PhilataOrm *orm = NULL;
  PhilataShareRepoRow row = { 0 };
  gboolean found = FALSE;

  g_return_val_if_fail(collection_id != NULL, FALSE);
  *collection_id = 0;

  if (!validate_token_format(share_token, error)) {
    return FALSE;
  }

  orm = philata_orm_open(config, error);
  if (orm == NULL) {
    return FALSE;
  }

  if (!philata_share_repo_lookup(orm, share_token, &row, &found, error)) {
    philata_orm_close(orm);
    return FALSE;
  }
  philata_orm_close(orm);

  if (found) {
    *collection_id = row.collection_id;
  }
  philata_share_repo_row_clear(&row);
  return TRUE;
}

gboolean
philata_share_authenticate_collection_link(const PhilataConfig *config,
                                               const gchar *share_token,
                                               const gchar *password,
                                               gboolean *authenticated,
                                               gint64 *collection_id,
                                               GError **error)
{
  PhilataOrm *orm = NULL;
  PhilataShareRepoRow row = { 0 };
  gboolean found = FALSE;

  g_return_val_if_fail(authenticated != NULL, FALSE);
  *authenticated = FALSE;
  if (collection_id != NULL) {
    *collection_id = 0;
  }

  if (!validate_token_format(share_token, error)) {
    return FALSE;
  }

  orm = philata_orm_open(config, error);
  if (orm == NULL) {
    return FALSE;
  }

  if (!philata_share_repo_lookup(orm, share_token, &row, &found, error)) {
    philata_orm_close(orm);
    return FALSE;
  }
  philata_orm_close(orm);

  if (collection_id != NULL && found) {
    *collection_id = row.collection_id;
  }
  if (row.collection_id != 0 && row.password_hash != NULL) {
    *authenticated = philata_auth_verify_password(password, row.password_hash);
  }

  philata_share_repo_row_clear(&row);
  return TRUE;
}

void
philata_share_link_free(PhilataShareLink *link)
{
  if (link == NULL) {
    return;
  }

  g_free(link->share_token);
  g_free(link->expires_at);
  g_free(link);
}

gboolean
philata_share_list_for_collection(const PhilataConfig *config,
                                      gint64 collection_id,
                                      GPtrArray **links,
                                      GError **error)
{
  PhilataOrm *orm = NULL;
  gboolean ok = FALSE;

  g_return_val_if_fail(links != NULL, FALSE);
  *links = NULL;

  orm = philata_orm_open(config, error);
  if (orm == NULL) {
    return FALSE;
  }

  ok = philata_share_repo_list_for_collection(orm, collection_id, links, error);
  philata_orm_close(orm);
  return ok;
}

gboolean
philata_share_revoke(const PhilataConfig *config,
                         const gchar *share_token,
                         GError **error)
{
  PhilataOrm *orm = NULL;
  gboolean ok = FALSE;

  if (!validate_token_format(share_token, error)) {
    return FALSE;
  }

  orm = philata_orm_open(config, error);
  if (orm == NULL) {
    return FALSE;
  }

  ok = philata_share_repo_revoke(orm, share_token, error);
  philata_orm_close(orm);
  return ok;
}
