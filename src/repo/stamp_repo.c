#include "stamp_repo.h"

gboolean
philatelist_stamp_repo_create(PhilatelistOrm *orm,
                              gint64 collection_id,
                              const gchar *title,
                              const gchar *description,
                              const gchar *image_path,
                              gint64 *stamp_id,
                              GError **error)
{
  GdaStatement *stmt = NULL;
  GdaSet *params = NULL;
  gint changed = 0;
  gboolean ok = FALSE;

  g_return_val_if_fail(orm != NULL, FALSE);
  g_return_val_if_fail(title != NULL, FALSE);
  if (stamp_id != NULL) {
    *stamp_id = 0;
  }

  stmt = philatelist_orm_parse_statement(orm,
                                         "INSERT INTO stamps(collection_id, title, description, image_path) "
                                         "VALUES (##collection_id::gint64, ##title::gchararray, ##description::gchararray, ##image_path::gchararray)",
                                         &params,
                                         error);
  if (stmt == NULL) {
    return FALSE;
  }

  if (!philatelist_orm_bind_int64(params, "collection_id", collection_id, error) ||
      !philatelist_orm_bind_string(params, "title", title, error) ||
      !philatelist_orm_bind_string(params, "description", description != NULL ? description : "", error) ||
      !philatelist_orm_bind_string(params, "image_path", image_path != NULL ? image_path : "", error)) {
    g_object_unref(params);
    g_object_unref(stmt);
    return FALSE;
  }

  changed = philatelist_orm_statement_execute_non_select(orm, stmt, params, error);
  g_object_unref(params);
  g_object_unref(stmt);

  if (changed == 1 && stamp_id != NULL) {
    ok = philatelist_orm_last_insert_id(orm, stamp_id, error);
  } else if (changed == 1) {
    ok = TRUE;
  }

  return ok;
}

static PhilatelistStamp *
stamp_from_model_row(GdaDataModel *model, gint row, GError **error)
{
  PhilatelistStamp *stamp = NULL;

  stamp = g_new0(PhilatelistStamp, 1);
  stamp->id = philatelist_orm_model_get_int64(model, 0, row, error);
  stamp->collection_id = philatelist_orm_model_get_int64(model, 1, row, error);
  stamp->title = philatelist_orm_model_dup_string(model, 2, row, error);
  stamp->description = philatelist_orm_model_dup_string(model, 3, row, error);
  stamp->image_path = philatelist_orm_model_dup_string(model, 4, row, error);

  if (error != NULL && *error != NULL) {
    philatelist_stamp_free(stamp);
    return NULL;
  }

  return stamp;
}

GPtrArray *
philatelist_stamp_repo_list_for_collection(PhilatelistOrm *orm,
                                            gint64 collection_id,
                                            GError **error)
{
  GdaStatement *stmt = NULL;
  GdaSet *params = NULL;
  GdaDataModel *model = NULL;
  GPtrArray *stamps = NULL;

  g_return_val_if_fail(orm != NULL, NULL);

  stmt = philatelist_orm_parse_statement(orm,
                                         "SELECT id, collection_id, title, description, image_path "
                                         "FROM stamps WHERE collection_id = ##collection_id::gint64 ORDER BY id ASC",
                                         &params,
                                         error);
  if (stmt == NULL) {
    return NULL;
  }

  if (!philatelist_orm_bind_int64(params, "collection_id", collection_id, error)) {
    g_object_unref(params);
    g_object_unref(stmt);
    return NULL;
  }

  model = philatelist_orm_statement_execute_select(orm, stmt, params, error);
  g_object_unref(params);
  g_object_unref(stmt);

  if (model != NULL) {
    stamps = g_ptr_array_new_with_free_func((GDestroyNotify) philatelist_stamp_free);
    for (gint row = 0; row < gda_data_model_get_n_rows(model); row++) {
      PhilatelistStamp *stamp = stamp_from_model_row(model, row, error);
      if (stamp == NULL) {
        g_ptr_array_unref(stamps);
        g_object_unref(model);
        return NULL;
      }
      g_ptr_array_add(stamps, stamp);
    }
    g_object_unref(model);
  }

  return stamps;
}

gboolean
philatelist_stamp_repo_get_by_id(PhilatelistOrm *orm,
                                  gint64 stamp_id,
                                  gboolean require_public_collection,
                                  PhilatelistStamp **stamp,
                                  GError **error)
{
  GdaStatement *stmt = NULL;
  GdaSet *params = NULL;
  GdaDataModel *model = NULL;
  const gchar *sql = NULL;

  g_return_val_if_fail(orm != NULL, FALSE);
  g_return_val_if_fail(stamp != NULL, FALSE);
  *stamp = NULL;

  sql = require_public_collection
    ? "SELECT stamps.id, stamps.collection_id, stamps.title, stamps.description, stamps.image_path "
      "FROM stamps JOIN collections ON collections.id = stamps.collection_id "
      "WHERE stamps.id = ##stamp_id::gint64 AND collections.is_public = 1 LIMIT 1"
    : "SELECT id, collection_id, title, description, image_path "
      "FROM stamps WHERE id = ##stamp_id::gint64 LIMIT 1";

  stmt = philatelist_orm_parse_statement(orm, sql, &params, error);
  if (stmt == NULL) {
    return FALSE;
  }

  if (!philatelist_orm_bind_int64(params, "stamp_id", stamp_id, error)) {
    g_object_unref(params);
    g_object_unref(stmt);
    return FALSE;
  }

  model = philatelist_orm_statement_execute_select(orm, stmt, params, error);
  g_object_unref(params);
  g_object_unref(stmt);

  if (model != NULL && gda_data_model_get_n_rows(model) > 0) {
    *stamp = stamp_from_model_row(model, 0, error);
    g_object_unref(model);
  } else if (model != NULL) {
    g_object_unref(model);
  }

  return error == NULL || *error == NULL;
}
