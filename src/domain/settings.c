#include "philata/settings.h"

#include "philata/orm.h"

gboolean
philata_settings_get(const PhilataConfig *config,
                     const gchar *key,
                     gchar **value,
                     GError **error)
{
  PhilataOrm *orm = NULL;
  GdaStatement *stmt = NULL;
  GdaSet *params = NULL;
  GdaDataModel *model = NULL;

  g_return_val_if_fail(key != NULL, FALSE);
  g_return_val_if_fail(value != NULL, FALSE);

  *value = NULL;

  orm = philata_orm_open(config, error);
  if (orm == NULL) {
    return FALSE;
  }

  stmt = philata_orm_parse_statement(orm,
                                     "SELECT setting_value FROM site_settings "
                                     "WHERE setting_key = ##key::gchararray LIMIT 1",
                                     &params,
                                     error);
  if (stmt == NULL) {
    philata_orm_close(orm);
    return FALSE;
  }

  if (!philata_orm_bind_string(params, "key", key, error)) {
    g_object_unref(params);
    g_object_unref(stmt);
    philata_orm_close(orm);
    return FALSE;
  }

  model = philata_orm_statement_execute_select(orm, stmt, params, error);
  g_object_unref(params);
  g_object_unref(stmt);

  if (model != NULL) {
    if (gda_data_model_get_n_rows(model) > 0) {
      *value = philata_orm_model_dup_string(model, 0, 0, NULL);
    }
    g_object_unref(model);
  }

  philata_orm_close(orm);
  return error == NULL || *error == NULL;
}

gboolean
philata_settings_set(const PhilataConfig *config,
                     const gchar *key,
                     const gchar *value,
                     GError **error)
{
  PhilataOrm *orm = NULL;
  GdaStatement *del_stmt = NULL;
  GdaStatement *ins_stmt = NULL;
  GdaSet *del_params = NULL;
  GdaSet *ins_params = NULL;

  g_return_val_if_fail(key != NULL, FALSE);
  g_return_val_if_fail(value != NULL, FALSE);

  orm = philata_orm_open(config, error);
  if (orm == NULL) {
    return FALSE;
  }

  if (!philata_orm_begin(orm, error)) {
    philata_orm_close(orm);
    return FALSE;
  }

  /* upsert：先删后插，跨 SQLite/MariaDB 通用，避免 ON CONFLICT/ON DUPLICATE 方言差异。 */
  del_stmt = philata_orm_parse_statement(orm,
                                         "DELETE FROM site_settings WHERE setting_key = ##key::gchararray",
                                         &del_params,
                                         error);
  if (del_stmt == NULL) {
    goto rollback;
  }
  if (!philata_orm_bind_string(del_params, "key", key, error)) {
    g_object_unref(del_params);
    g_object_unref(del_stmt);
    goto rollback;
  }
  philata_orm_statement_execute_non_select(orm, del_stmt, del_params, error);
  g_object_unref(del_params);
  g_object_unref(del_stmt);
  if (error != NULL && *error != NULL) {
    goto rollback;
  }

  ins_stmt = philata_orm_parse_statement(orm,
                                         "INSERT INTO site_settings (setting_key, setting_value) "
                                         "VALUES (##key::gchararray, ##value::gchararray)",
                                         &ins_params,
                                         error);
  if (ins_stmt == NULL) {
    goto rollback;
  }
  if (!philata_orm_bind_string(ins_params, "key", key, error) ||
      !philata_orm_bind_string(ins_params, "value", value, error)) {
    g_object_unref(ins_params);
    g_object_unref(ins_stmt);
    goto rollback;
  }
  philata_orm_statement_execute_non_select(orm, ins_stmt, ins_params, error);
  g_object_unref(ins_params);
  g_object_unref(ins_stmt);
  if (error != NULL && *error != NULL) {
    goto rollback;
  }

  if (!philata_orm_commit(orm, error)) {
    goto rollback;
  }

  philata_orm_close(orm);
  return TRUE;

rollback:
  philata_orm_rollback(orm);
  philata_orm_close(orm);
  return FALSE;
}
