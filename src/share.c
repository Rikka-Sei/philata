#include "philatelist/share.h"

#include <sodium.h>

#include "philatelist/auth.h"
#include "philatelist/collection.h"
#include "philatelist/orm.h"

#define PHILATELIST_SHARE_TOKEN_BYTES 24
#define PHILATELIST_SHARE_TOKEN_HEX_BYTES ((PHILATELIST_SHARE_TOKEN_BYTES * 2) + 1)

typedef struct {
  gint64 collection_id;
  gchar *password_hash;
} ShareLookupRow;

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

static void
share_lookup_row_clear(ShareLookupRow *row)
{
  if (row == NULL) {
    return;
  }

  g_free(row->password_hash);
}

static gboolean
share_lookup_row_load(const PhilatelistConfig *config,
                      const gchar *share_token,
                      ShareLookupRow *row,
                      GError **error)
{
  PhilatelistOrm *orm = NULL;
  GdaStatement *stmt = NULL;
  GdaSet *params = NULL;
  GdaDataModel *model = NULL;
  const GValue *collection_id_value = NULL;
  const GValue *password_hash_value = NULL;

  memset(row, 0, sizeof(*row));

  if (!validate_token_format(share_token, error)) {
    return FALSE;
  }

  orm = philatelist_orm_open(config, error);
  if (orm == NULL) {
    return FALSE;
  }

  stmt = philatelist_orm_parse_statement(orm,
                                         "SELECT collection_id, password_hash "
                                         "FROM collection_share_links "
                                         "WHERE share_token = ##share_token::gchararray LIMIT 1",
                                         &params,
                                         error);
  if (stmt != NULL &&
      gda_set_set_holder_value(params, error, "share_token", share_token, NULL)) {
    model = philatelist_orm_statement_execute_select(orm, stmt, params, error);
  }

  if (params != NULL) {
    g_object_unref(params);
  }
  if (stmt != NULL) {
    g_object_unref(stmt);
  }

  if (model != NULL && gda_data_model_get_n_rows(model) > 0) {
    collection_id_value = gda_data_model_get_value_at(model, 0, 0, error);
    password_hash_value = gda_data_model_get_value_at(model, 1, 0, error);
    if (collection_id_value != NULL && password_hash_value != NULL) {
      row->collection_id = philatelist_orm_value_as_int64(collection_id_value);
      row->password_hash = philatelist_orm_value_dup_string(password_hash_value);
    }
    g_object_unref(model);
  } else if (model != NULL) {
    g_object_unref(model);
  }

  philatelist_orm_close(orm);
  return error == NULL || *error == NULL;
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
                                         gchar **share_token,
                                         GError **error)
{
  PhilatelistCollection *collection = NULL;
  PhilatelistOrm *orm = NULL;
  GdaStatement *stmt = NULL;
  GdaSet *params = NULL;
  gchar *generated_token = NULL;
  gchar *password_hash = NULL;
  gint changed = -1;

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

  /* 每条分享链接都是独立 token + 独立密码摘要，方便后续扩展过期与撤销。 */
  stmt = philatelist_orm_parse_statement(orm,
                                         "INSERT INTO collection_share_links(collection_id, share_token, password_hash, created_at) "
                                         "VALUES (##collection_id::gint64, ##share_token::gchararray, ##password_hash::gchararray, CURRENT_TIMESTAMP)",
                                         &params,
                                         error);
  if (stmt != NULL &&
      gda_set_set_holder_value(params, error, "collection_id", collection_id, NULL) &&
      gda_set_set_holder_value(params, error, "share_token", generated_token, NULL) &&
      gda_set_set_holder_value(params, error, "password_hash", password_hash, NULL)) {
    changed = philatelist_orm_statement_execute_non_select(orm, stmt, params, error);
  }

  if (params != NULL) {
    g_object_unref(params);
  }
  if (stmt != NULL) {
    g_object_unref(stmt);
  }
  philatelist_orm_close(orm);
  philatelist_collection_free(collection);
  g_free(password_hash);

  if (!philatelist_orm_non_select_succeeded(changed) || changed == 0) {
    g_free(generated_token);
    return FALSE;
  }

  *share_token = generated_token;
  return TRUE;
}

gboolean
philatelist_share_lookup_collection_id(const PhilatelistConfig *config,
                                       const gchar *share_token,
                                       gint64 *collection_id,
                                       GError **error)
{
  ShareLookupRow row;
  gboolean ok = FALSE;

  g_return_val_if_fail(collection_id != NULL, FALSE);
  *collection_id = 0;

  ok = share_lookup_row_load(config, share_token, &row, error);
  if (ok) {
    *collection_id = row.collection_id;
  }
  share_lookup_row_clear(&row);
  return ok;
}

gboolean
philatelist_share_authenticate_collection_link(const PhilatelistConfig *config,
                                               const gchar *share_token,
                                               const gchar *password,
                                               gboolean *authenticated,
                                               gint64 *collection_id,
                                               GError **error)
{
  ShareLookupRow row;
  gboolean ok = FALSE;

  g_return_val_if_fail(authenticated != NULL, FALSE);
  *authenticated = FALSE;
  if (collection_id != NULL) {
    *collection_id = 0;
  }

  ok = share_lookup_row_load(config, share_token, &row, error);
  if (!ok) {
    return FALSE;
  }

  if (collection_id != NULL) {
    *collection_id = row.collection_id;
  }
  if (row.collection_id != 0 && row.password_hash != NULL) {
    *authenticated = philatelist_auth_verify_password(password, row.password_hash);
  }

  share_lookup_row_clear(&row);
  return TRUE;
}
