#include "share_repo.h"

void
philata_share_repo_row_clear(PhilataShareRepoRow *row)
{
  if (row == NULL) {
    return;
  }

  g_free(row->password_hash);
}

gboolean
philata_share_repo_lookup(PhilataOrm *orm,
                              const gchar *share_token,
                              PhilataShareRepoRow *row,
                              gboolean *found,
                              GError **error)
{
  GdaStatement *stmt = NULL;
  GdaSet *params = NULL;
  GdaDataModel *model = NULL;

  g_return_val_if_fail(orm != NULL, FALSE);
  g_return_val_if_fail(share_token != NULL, FALSE);
  g_return_val_if_fail(row != NULL, FALSE);
  g_return_val_if_fail(found != NULL, FALSE);

  memset(row, 0, sizeof(*row));
  *found = FALSE;

  stmt = philata_orm_parse_statement(orm,
                                         "SELECT collection_id, password_hash "
                                         "FROM collection_share_links "
                                         "WHERE share_token = ##share_token::gchararray "
                                         "AND (expires_at IS NULL OR expires_at > CURRENT_TIMESTAMP) "
                                         "LIMIT 1",
                                         &params,
                                         error);
  if (stmt == NULL) {
    return FALSE;
  }

  if (!philata_orm_bind_string(params, "share_token", share_token, error)) {
    g_object_unref(params);
    g_object_unref(stmt);
    return FALSE;
  }

  model = philata_orm_statement_execute_select(orm, stmt, params, error);
  g_object_unref(params);
  g_object_unref(stmt);

  if (model != NULL && gda_data_model_get_n_rows(model) > 0) {
    row->collection_id = philata_orm_model_get_int64(model, 0, 0, error);
    row->password_hash = philata_orm_model_dup_string(model, 1, 0, error);
    *found = TRUE;
    g_object_unref(model);
  } else if (model != NULL) {
    g_object_unref(model);
  }

  return error == NULL || *error == NULL;
}

gboolean
philata_share_repo_create(PhilataOrm *orm,
                              gint64 collection_id,
                              const gchar *share_token,
                              const gchar *password_hash,
                              const gchar *expires_at,
                              GError **error)
{
  GdaStatement *stmt = NULL;
  GdaSet *params = NULL;
  gint changed = -1;

  g_return_val_if_fail(orm != NULL, FALSE);
  g_return_val_if_fail(share_token != NULL, FALSE);
  g_return_val_if_fail(password_hash != NULL, FALSE);

  if (expires_at != NULL) {
    stmt = philata_orm_parse_statement(orm,
                                           "INSERT INTO collection_share_links(collection_id, share_token, password_hash, expires_at, created_at) "
                                           "VALUES (##collection_id::gint64, ##share_token::gchararray, ##password_hash::gchararray, ##expires_at::gchararray, CURRENT_TIMESTAMP)",
                                           &params,
                                           error);
  } else {
    stmt = philata_orm_parse_statement(orm,
                                           "INSERT INTO collection_share_links(collection_id, share_token, password_hash, created_at) "
                                           "VALUES (##collection_id::gint64, ##share_token::gchararray, ##password_hash::gchararray, CURRENT_TIMESTAMP)",
                                           &params,
                                           error);
  }
  if (stmt == NULL) {
    return FALSE;
  }

  if (!philata_orm_bind_int64(params, "collection_id", collection_id, error) ||
      !philata_orm_bind_string(params, "share_token", share_token, error) ||
      !philata_orm_bind_string(params, "password_hash", password_hash, error) ||
      (expires_at != NULL &&
       !philata_orm_bind_string(params, "expires_at", expires_at, error))) {
    g_object_unref(params);
    g_object_unref(stmt);
    return FALSE;
  }

  changed = philata_orm_statement_execute_non_select(orm, stmt, params, error);
  g_object_unref(params);
  g_object_unref(stmt);

  return philata_orm_non_select_succeeded(changed) && changed > 0;
}
