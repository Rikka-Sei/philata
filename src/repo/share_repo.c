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

/* expires_at 列允许为 SQL NULL；规整为 C NULL，避免 gda_value_stringify 产出字面 "NULL"。 */
static gchar *
dup_string_or_null(GdaDataModel *model, gint column, gint row, GError **error)
{
  const GValue *value = philata_orm_model_get_value(model, column, row, error);

  if (value == NULL || gda_value_is_null(value)) {
    return NULL;
  }
  return philata_orm_value_dup_string(value);
}

static PhilataShareLink *
share_link_from_model_row(GdaDataModel *model, gint row, GError **error)
{
  PhilataShareLink *link = g_new0(PhilataShareLink, 1);
  link->share_token = philata_orm_model_dup_string(model, 0, row, error);
  link->expires_at = dup_string_or_null(model, 1, row, error);
  /* (password_hash IS NOT NULL) 由数据库返回 0/1 整数。 */
  link->has_password = philata_orm_model_get_int64(model, 2, row, error) != 0;
  if (error != NULL && *error != NULL) {
    philata_share_link_free(link);
    return NULL;
  }
  return link;
}

gboolean
philata_share_repo_list_for_collection(PhilataOrm *orm,
                                           gint64 collection_id,
                                           GPtrArray **links,
                                           GError **error)
{
  GdaStatement *stmt = NULL;
  GdaSet *params = NULL;
  GdaDataModel *model = NULL;
  GPtrArray *result = NULL;

  g_return_val_if_fail(orm != NULL, FALSE);
  g_return_val_if_fail(links != NULL, FALSE);

  *links = NULL;

  stmt = philata_orm_parse_statement(orm,
                                         "SELECT share_token, expires_at, "
                                         "(password_hash IS NOT NULL) "
                                         "FROM collection_share_links "
                                         "WHERE collection_id = ##collection_id::gint64 "
                                         "ORDER BY created_at ASC, id ASC",
                                         &params,
                                         error);
  if (stmt == NULL) {
    return FALSE;
  }

  if (!philata_orm_bind_int64(params, "collection_id", collection_id, error)) {
    g_object_unref(params);
    g_object_unref(stmt);
    return FALSE;
  }

  model = philata_orm_statement_execute_select(orm, stmt, params, error);
  g_object_unref(params);
  g_object_unref(stmt);

  if (model == NULL) {
    return FALSE;
  }

  result = g_ptr_array_new_with_free_func((GDestroyNotify) philata_share_link_free);
  for (gint row = 0; row < gda_data_model_get_n_rows(model); row++) {
    PhilataShareLink *link = share_link_from_model_row(model, row, error);
    if (link == NULL) {
      g_ptr_array_unref(result);
      g_object_unref(model);
      return FALSE;
    }
    g_ptr_array_add(result, link);
  }
  g_object_unref(model);

  *links = result;
  return TRUE;
}

gboolean
philata_share_repo_revoke(PhilataOrm *orm,
                              const gchar *share_token,
                              GError **error)
{
  GdaStatement *stmt = NULL;
  GdaSet *params = NULL;
  gint changed = -1;

  g_return_val_if_fail(orm != NULL, FALSE);
  g_return_val_if_fail(share_token != NULL, FALSE);

  stmt = philata_orm_parse_statement(orm,
                                         "DELETE FROM collection_share_links "
                                         "WHERE share_token = ##share_token::gchararray",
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

  changed = philata_orm_statement_execute_non_select(orm, stmt, params, error);
  g_object_unref(params);
  g_object_unref(stmt);

  return philata_orm_non_select_succeeded(changed);
}
