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

gboolean
philatelist_stamp_repo_update_exif(PhilatelistOrm *orm,
                                   gint64 stamp_id,
                                   const PhilatelistExif *exif,
                                   GError **error)
{
  GdaStatement *stmt = NULL;
  GdaSet *params = NULL;

  g_return_val_if_fail(orm != NULL, FALSE);
  g_return_val_if_fail(exif != NULL, FALSE);

  stmt = philatelist_orm_parse_statement(orm,
                                         "UPDATE stamps SET "
                                         "exif_taken_at = ##taken_at::gchararray, "
                                         "exif_camera_make = ##camera_make::gchararray, "
                                         "exif_camera_model = ##camera_model::gchararray, "
                                         "exif_gps_latitude = ##gps_latitude::gchararray, "
                                         "exif_gps_longitude = ##gps_longitude::gchararray "
                                         "WHERE id = ##stamp_id::gint64",
                                         &params,
                                         error);
  if (stmt == NULL) {
    return FALSE;
  }

  if (!philatelist_orm_bind_string(params, "taken_at", exif->taken_at != NULL ? exif->taken_at : "", error) ||
      !philatelist_orm_bind_string(params, "camera_make", exif->camera_make != NULL ? exif->camera_make : "", error) ||
      !philatelist_orm_bind_string(params, "camera_model", exif->camera_model != NULL ? exif->camera_model : "", error) ||
      !philatelist_orm_bind_string(params, "gps_latitude", exif->gps_latitude != NULL ? exif->gps_latitude : "", error) ||
      !philatelist_orm_bind_string(params, "gps_longitude", exif->gps_longitude != NULL ? exif->gps_longitude : "", error) ||
      !philatelist_orm_bind_int64(params, "stamp_id", stamp_id, error)) {
    g_object_unref(params);
    g_object_unref(stmt);
    return FALSE;
  }

  philatelist_orm_statement_execute_non_select(orm, stmt, params, error);
  g_object_unref(params);
  g_object_unref(stmt);

  return error == NULL || *error == NULL;
}

/* EXIF 列允许为 SQL NULL；规整为 C NULL，避免 gda_value_stringify 产出字面 "NULL"。 */
static gchar *
dup_string_or_null(GdaDataModel *model, gint column, gint row, GError **error)
{
  const GValue *value = philatelist_orm_model_get_value(model, column, row, error);

  if (value == NULL || gda_value_is_null(value)) {
    return NULL;
  }
  return philatelist_orm_value_dup_string(value);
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
  stamp->exif_taken_at = dup_string_or_null(model, 5, row, error);
  stamp->exif_camera_make = dup_string_or_null(model, 6, row, error);
  stamp->exif_camera_model = dup_string_or_null(model, 7, row, error);
  stamp->exif_gps_latitude = dup_string_or_null(model, 8, row, error);
  stamp->exif_gps_longitude = dup_string_or_null(model, 9, row, error);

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
                                         "SELECT id, collection_id, title, description, image_path, "
                                         "exif_taken_at, exif_camera_make, exif_camera_model, exif_gps_latitude, exif_gps_longitude "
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
    ? "SELECT stamps.id, stamps.collection_id, stamps.title, stamps.description, stamps.image_path, "
      "stamps.exif_taken_at, stamps.exif_camera_make, stamps.exif_camera_model, stamps.exif_gps_latitude, stamps.exif_gps_longitude "
      "FROM stamps JOIN collections ON collections.id = stamps.collection_id "
      "WHERE stamps.id = ##stamp_id::gint64 AND collections.is_public = 1 LIMIT 1"
    : "SELECT id, collection_id, title, description, image_path, "
      "exif_taken_at, exif_camera_make, exif_camera_model, exif_gps_latitude, exif_gps_longitude "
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

gboolean
philatelist_stamp_repo_image_visibility(PhilatelistOrm *orm,
                                        const gchar *image_path,
                                        gboolean *found,
                                        gboolean *is_public,
                                        gint64 *collection_id,
                                        GError **error)
{
  GdaStatement *stmt = NULL;
  GdaSet *params = NULL;
  GdaDataModel *model = NULL;

  g_return_val_if_fail(orm != NULL, FALSE);
  g_return_val_if_fail(found != NULL, FALSE);
  g_return_val_if_fail(image_path != NULL, FALSE);

  *found = FALSE;
  if (is_public != NULL) {
    *is_public = FALSE;
  }
  if (collection_id != NULL) {
    *collection_id = 0;
  }

  stmt = philatelist_orm_parse_statement(orm,
                                         "SELECT collections.id, collections.is_public "
                                         "FROM stamps JOIN collections ON collections.id = stamps.collection_id "
                                         "WHERE stamps.image_path = ##image_path::gchararray LIMIT 1",
                                         &params,
                                         error);
  if (stmt == NULL) {
    return FALSE;
  }

  if (!philatelist_orm_bind_string(params, "image_path", image_path, error)) {
    g_object_unref(params);
    g_object_unref(stmt);
    return FALSE;
  }

  model = philatelist_orm_statement_execute_select(orm, stmt, params, error);
  g_object_unref(params);
  g_object_unref(stmt);

  if (model != NULL && gda_data_model_get_n_rows(model) > 0) {
    gint64 owner_id = philatelist_orm_model_get_int64(model, 0, 0, error);
    gint64 visibility = philatelist_orm_model_get_int64(model, 1, 0, error);

    *found = TRUE;
    if (collection_id != NULL) {
      *collection_id = owner_id;
    }
    if (is_public != NULL) {
      *is_public = (visibility != 0);
    }
    g_object_unref(model);
  } else if (model != NULL) {
    g_object_unref(model);
  }

  return error == NULL || *error == NULL;
}
