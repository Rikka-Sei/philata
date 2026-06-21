#include "auth_repo.h"

gboolean
philata_auth_repo_lookup_password_hash(PhilataOrm *orm,
                                           const gchar *username,
                                           gchar **password_hash,
                                           GError **error)
{
  GdaStatement *stmt = NULL;
  GdaSet *params = NULL;
  GdaDataModel *model = NULL;
  const GValue *value = NULL;

  g_return_val_if_fail(orm != NULL, FALSE);
  g_return_val_if_fail(username != NULL, FALSE);
  g_return_val_if_fail(password_hash != NULL, FALSE);

  *password_hash = NULL;

  stmt = philata_orm_parse_statement(orm,
                                         "SELECT password_hash FROM admin_users WHERE username = ##username::gchararray LIMIT 1",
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
    value = gda_data_model_get_value_at(model, 0, 0, error);
    if (value != NULL) {
      *password_hash = g_strdup(g_value_get_string(value));
    }
  }

  g_object_unref(model);
  return error == NULL || *error == NULL;
}

GPtrArray *
philata_auth_repo_list_admin_usernames(PhilataOrm *orm,
                                           GError **error)
{
  GPtrArray *usernames = NULL;
  GdaDataModel *model = NULL;

  g_return_val_if_fail(orm != NULL, NULL);

  usernames = g_ptr_array_new_with_free_func(g_free);
  model = philata_orm_execute_select(orm,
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

gboolean
philata_auth_repo_create_admin(PhilataOrm *orm,
                                   const gchar *username,
                                   const gchar *password_hash,
                                   GError **error)
{
  GdaStatement *stmt = NULL;
  GdaSet *params = NULL;
  gint changed = 0;
  gboolean ok = FALSE;

  g_return_val_if_fail(orm != NULL, FALSE);
  g_return_val_if_fail(username != NULL, FALSE);
  g_return_val_if_fail(password_hash != NULL, FALSE);

  stmt = philata_orm_parse_statement(orm,
                                         "INSERT INTO admin_users(username, password_hash) "
                                         "VALUES (##username::gchararray, ##password_hash::gchararray)",
                                         &params,
                                         error);
  if (stmt == NULL) {
    return FALSE;
  }

  if (!philata_orm_bind_string(params, "username", username, error) ||
      !philata_orm_bind_string(params, "password_hash", password_hash, error)) {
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

gint
philata_auth_repo_set_password_hash(PhilataOrm *orm,
                                        const gchar *username,
                                        const gchar *password_hash,
                                        GError **error)
{
  GdaStatement *stmt = NULL;
  GdaSet *params = NULL;
  gint changed = 0;

  g_return_val_if_fail(orm != NULL, -1);
  g_return_val_if_fail(username != NULL, -1);
  g_return_val_if_fail(password_hash != NULL, -1);

  stmt = philata_orm_parse_statement(orm,
                                         "UPDATE admin_users SET password_hash = ##password_hash::gchararray "
                                         "WHERE username = ##username::gchararray",
                                         &params,
                                         error);
  if (stmt == NULL) {
    return -1;
  }

  if (!philata_orm_bind_string(params, "password_hash", password_hash, error) ||
      !philata_orm_bind_string(params, "username", username, error)) {
    g_object_unref(params);
    g_object_unref(stmt);
    return -1;
  }

  changed = philata_orm_statement_execute_non_select(orm, stmt, params, error);
  g_object_unref(params);
  g_object_unref(stmt);
  return changed;
}

gint
philata_auth_repo_delete_admin(PhilataOrm *orm,
                                   const gchar *username,
                                   GError **error)
{
  GdaStatement *stmt = NULL;
  GdaSet *params = NULL;
  gint changed = 0;

  g_return_val_if_fail(orm != NULL, -1);
  g_return_val_if_fail(username != NULL, -1);

  stmt = philata_orm_parse_statement(orm,
                                         "DELETE FROM admin_users WHERE username = ##username::gchararray",
                                         &params,
                                         error);
  if (stmt == NULL) {
    return -1;
  }

  if (!philata_orm_bind_string(params, "username", username, error)) {
    g_object_unref(params);
    g_object_unref(stmt);
    return -1;
  }

  changed = philata_orm_statement_execute_non_select(orm, stmt, params, error);
  g_object_unref(params);
  g_object_unref(stmt);
  return changed;
}
