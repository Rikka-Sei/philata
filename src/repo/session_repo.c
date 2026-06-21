#include "session_repo.h"

gboolean
philata_session_repo_lookup_admin_id(PhilataOrm *orm,
                                         const gchar *username,
                                         gint64 *admin_id,
                                         gboolean *found,
                                         GError **error)
{
  GdaStatement *stmt = NULL;
  GdaSet *params = NULL;
  GdaDataModel *model = NULL;

  g_return_val_if_fail(orm != NULL, FALSE);
  g_return_val_if_fail(username != NULL, FALSE);
  g_return_val_if_fail(admin_id != NULL, FALSE);
  g_return_val_if_fail(found != NULL, FALSE);

  *admin_id = 0;
  *found = FALSE;

  stmt = philata_orm_parse_statement(orm,
                                         "SELECT id FROM admin_users WHERE username = ##username::gchararray LIMIT 1",
                                         &params,
                                         error);
  if (stmt == NULL) {
    return FALSE;
  }

  if (!philata_orm_bind_string(params, "username", username, error)) {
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

  if (gda_data_model_get_n_rows(model) > 0) {
    *admin_id = philata_orm_model_get_int64(model, 0, 0, error);
    *found = TRUE;
  }

  g_object_unref(model);
  return error == NULL || *error == NULL;
}

gboolean
philata_session_repo_create(PhilataOrm *orm,
                                gint64 admin_user_id,
                                const gchar *session_token,
                                const gchar *expires_at,
                                GError **error)
{
  GdaStatement *stmt = NULL;
  GdaSet *params = NULL;
  gint changed = 0;
  gboolean ok = FALSE;

  g_return_val_if_fail(orm != NULL, FALSE);
  g_return_val_if_fail(session_token != NULL, FALSE);
  g_return_val_if_fail(expires_at != NULL, FALSE);

  stmt = philata_orm_parse_statement(orm,
                                         "INSERT INTO admin_sessions(admin_user_id, session_token, expires_at) "
                                         "VALUES (##admin_id::gint64, ##session_token::gchararray, ##expires_at::gchararray)",
                                         &params,
                                         error);
  if (stmt == NULL) {
    return FALSE;
  }

  if (!philata_orm_bind_int64(params, "admin_id", admin_user_id, error) ||
      !philata_orm_bind_string(params, "session_token", session_token, error) ||
      !philata_orm_bind_string(params, "expires_at", expires_at, error)) {
    g_object_unref(params);
    g_object_unref(stmt);
    return FALSE;
  }

  changed = philata_orm_statement_execute_non_select(orm, stmt, params, error);
  ok = (changed == 1);

  g_object_unref(params);
  g_object_unref(stmt);
  return ok;
}

gboolean
philata_session_repo_lookup(PhilataOrm *orm,
                                const gchar *session_token,
                                gchar **username,
                                gchar **expires_at,
                                GError **error)
{
  GdaStatement *stmt = NULL;
  GdaSet *params = NULL;
  GdaDataModel *model = NULL;

  g_return_val_if_fail(orm != NULL, FALSE);
  g_return_val_if_fail(session_token != NULL, FALSE);
  g_return_val_if_fail(username != NULL, FALSE);
  g_return_val_if_fail(expires_at != NULL, FALSE);

  *username = NULL;
  *expires_at = NULL;

  stmt = philata_orm_parse_statement(orm,
                                         "SELECT admin_users.username, admin_sessions.expires_at "
                                         "FROM admin_sessions "
                                         "JOIN admin_users ON admin_users.id = admin_sessions.admin_user_id "
                                         "WHERE admin_sessions.session_token = ##session_token::gchararray "
                                         "LIMIT 1",
                                         &params,
                                         error);
  if (stmt == NULL) {
    return FALSE;
  }

  if (!philata_orm_bind_string(params, "session_token", session_token, error)) {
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

  if (gda_data_model_get_n_rows(model) > 0) {
    *username = philata_orm_model_dup_string(model, 0, 0, error);
    *expires_at = philata_orm_model_dup_string(model, 1, 0, error);
  }

  g_object_unref(model);
  return error == NULL || *error == NULL;
}

gint
philata_session_repo_revoke(PhilataOrm *orm,
                                const gchar *session_token,
                                GError **error)
{
  GdaStatement *stmt = NULL;
  GdaSet *params = NULL;
  gint changed = -1;

  g_return_val_if_fail(orm != NULL, -1);
  g_return_val_if_fail(session_token != NULL, -1);

  stmt = philata_orm_parse_statement(orm,
                                         "DELETE FROM admin_sessions WHERE session_token = ##session_token::gchararray",
                                         &params,
                                         error);
  if (stmt == NULL) {
    return -1;
  }

  if (!philata_orm_bind_string(params, "session_token", session_token, error)) {
    g_object_unref(params);
    g_object_unref(stmt);
    return -1;
  }

  changed = philata_orm_statement_execute_non_select(orm, stmt, params, error);
  g_object_unref(params);
  g_object_unref(stmt);
  return changed;
}
