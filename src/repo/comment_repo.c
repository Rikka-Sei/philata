#include "comment_repo.h"

static PhilatelistComment *
comment_from_model_row(GdaDataModel *model, gint row, GError **error)
{
  PhilatelistComment *c = g_new0(PhilatelistComment, 1);

  c->id = philatelist_orm_model_get_int64(model, 0, row, error);
  c->stamp_id = philatelist_orm_model_get_int64(model, 1, row, error);
  c->author_name = philatelist_orm_model_dup_string(model, 2, row, error);
  c->author_email = philatelist_orm_model_dup_string(model, 3, row, error);
  c->body = philatelist_orm_model_dup_string(model, 4, row, error);
  c->status = philatelist_orm_model_dup_string(model, 5, row, error);
  c->created_at = philatelist_orm_model_dup_string(model, 6, row, error);

  if (error != NULL && *error != NULL) {
    philatelist_comment_free(c);
    return NULL;
  }
  return c;
}

static GPtrArray *
collect_comments(GdaDataModel *model, GError **error)
{
  GPtrArray *results = g_ptr_array_new_with_free_func((GDestroyNotify) philatelist_comment_free);

  for (gint row = 0; row < gda_data_model_get_n_rows(model); row++) {
    PhilatelistComment *comment = comment_from_model_row(model, row, error);
    if (comment == NULL) {
      g_ptr_array_unref(results);
      return NULL;
    }
    g_ptr_array_add(results, comment);
  }
  return results;
}

gboolean
philatelist_comment_repo_create(PhilatelistOrm *orm,
                                gint64 stamp_id,
                                const gchar *author_name,
                                const gchar *author_email,
                                const gchar *body,
                                const gchar *author_ip,
                                gint64 *comment_id,
                                GError **error)
{
  GdaStatement *stmt = NULL;
  GdaSet *params = NULL;
  gint changed = 0;
  gboolean ok = FALSE;

  g_return_val_if_fail(orm != NULL, FALSE);
  g_return_val_if_fail(author_name != NULL, FALSE);
  g_return_val_if_fail(body != NULL, FALSE);
  if (comment_id != NULL) {
    *comment_id = 0;
  }

  /* status and created_at fall back to their column defaults ('pending' /
   * CURRENT_TIMESTAMP), enforcing pre-moderation at the storage layer. */
  stmt = philatelist_orm_parse_statement(orm,
                                         "INSERT INTO comments(stamp_id, author_name, author_email, body, author_ip) "
                                         "VALUES (##stamp_id::gint64, ##author_name::gchararray, ##author_email::gchararray, "
                                         "##body::gchararray, ##author_ip::gchararray)",
                                         &params,
                                         error);
  if (stmt == NULL) {
    return FALSE;
  }

  if (!philatelist_orm_bind_int64(params, "stamp_id", stamp_id, error) ||
      !philatelist_orm_bind_string(params, "author_name", author_name, error) ||
      !philatelist_orm_bind_string(params, "author_email", author_email != NULL ? author_email : "", error) ||
      !philatelist_orm_bind_string(params, "body", body, error) ||
      !philatelist_orm_bind_string(params, "author_ip", author_ip != NULL ? author_ip : "", error)) {
    g_object_unref(params);
    g_object_unref(stmt);
    return FALSE;
  }

  changed = philatelist_orm_statement_execute_non_select(orm, stmt, params, error);
  g_object_unref(params);
  g_object_unref(stmt);

  if (changed == 1 && comment_id != NULL) {
    ok = philatelist_orm_last_insert_id(orm, comment_id, error);
  } else if (changed == 1) {
    ok = TRUE;
  }
  return ok;
}

GPtrArray *
philatelist_comment_repo_list_by_stamp_status(PhilatelistOrm *orm,
                                              gint64 stamp_id,
                                              const gchar *status,
                                              GError **error)
{
  GdaStatement *stmt = NULL;
  GdaSet *params = NULL;
  GdaDataModel *model = NULL;
  GPtrArray *results = NULL;

  g_return_val_if_fail(orm != NULL, NULL);
  g_return_val_if_fail(status != NULL, NULL);

  stmt = philatelist_orm_parse_statement(orm,
                                         "SELECT id, stamp_id, author_name, author_email, body, status, created_at "
                                         "FROM comments WHERE stamp_id = ##stamp_id::gint64 AND status = ##status::gchararray "
                                         "ORDER BY id ASC",
                                         &params,
                                         error);
  if (stmt == NULL) {
    return NULL;
  }

  if (!philatelist_orm_bind_int64(params, "stamp_id", stamp_id, error) ||
      !philatelist_orm_bind_string(params, "status", status, error)) {
    g_object_unref(params);
    g_object_unref(stmt);
    return NULL;
  }

  model = philatelist_orm_statement_execute_select(orm, stmt, params, error);
  g_object_unref(params);
  g_object_unref(stmt);
  if (model == NULL) {
    return NULL;
  }

  results = collect_comments(model, error);
  g_object_unref(model);
  return results;
}

GPtrArray *
philatelist_comment_repo_list_by_status(PhilatelistOrm *orm,
                                        const gchar *status,
                                        GError **error)
{
  GdaStatement *stmt = NULL;
  GdaSet *params = NULL;
  GdaDataModel *model = NULL;
  GPtrArray *results = NULL;

  g_return_val_if_fail(orm != NULL, NULL);
  g_return_val_if_fail(status != NULL, NULL);

  stmt = philatelist_orm_parse_statement(orm,
                                         "SELECT id, stamp_id, author_name, author_email, body, status, created_at "
                                         "FROM comments WHERE status = ##status::gchararray ORDER BY id DESC",
                                         &params,
                                         error);
  if (stmt == NULL) {
    return NULL;
  }

  if (!philatelist_orm_bind_string(params, "status", status, error)) {
    g_object_unref(params);
    g_object_unref(stmt);
    return NULL;
  }

  model = philatelist_orm_statement_execute_select(orm, stmt, params, error);
  g_object_unref(params);
  g_object_unref(stmt);
  if (model == NULL) {
    return NULL;
  }

  results = collect_comments(model, error);
  g_object_unref(model);
  return results;
}

gboolean
philatelist_comment_repo_update_status(PhilatelistOrm *orm,
                                       gint64 comment_id,
                                       const gchar *status,
                                       gboolean *updated,
                                       GError **error)
{
  GdaStatement *stmt = NULL;
  GdaSet *params = NULL;
  gint changed = 0;

  g_return_val_if_fail(orm != NULL, FALSE);
  g_return_val_if_fail(status != NULL, FALSE);
  if (updated != NULL) {
    *updated = FALSE;
  }

  stmt = philatelist_orm_parse_statement(orm,
                                         "UPDATE comments SET status = ##status::gchararray "
                                         "WHERE id = ##comment_id::gint64",
                                         &params,
                                         error);
  if (stmt == NULL) {
    return FALSE;
  }

  if (!philatelist_orm_bind_string(params, "status", status, error) ||
      !philatelist_orm_bind_int64(params, "comment_id", comment_id, error)) {
    g_object_unref(params);
    g_object_unref(stmt);
    return FALSE;
  }

  changed = philatelist_orm_statement_execute_non_select(orm, stmt, params, error);
  g_object_unref(params);
  g_object_unref(stmt);

  if (!philatelist_orm_non_select_succeeded(changed)) {
    return FALSE;
  }
  if (updated != NULL) {
    *updated = (changed > 0);
  }
  return TRUE;
}
