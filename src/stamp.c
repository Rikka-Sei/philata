#include "philatelist/stamp.h"

#include "philatelist/collection.h"
#include "philatelist/input.h"
#include "philatelist/orm.h"

typedef struct {
  gchar *title;
  gchar *description;
  gchar *image_path;
} NormalizedStampInput;

static void
normalized_stamp_input_clear(NormalizedStampInput *input)
{
  if (input == NULL) {
    return;
  }

  g_free(input->title);
  g_free(input->description);
  g_free(input->image_path);
}

static gboolean
normalize_optional_text(const gchar *raw,
                        gsize max_length,
                        gchar **normalized,
                        PhilatelistStampError code,
                        GError **error)
{
  gchar *value = NULL;

  if (raw == NULL) {
    *normalized = g_strdup("");
    return TRUE;
  }

  if (!g_utf8_validate(raw, -1, NULL)) {
    g_set_error(error,
                PHILATELIST_STAMP_ERROR,
                code,
                "field must be valid UTF-8");
    return FALSE;
  }

  value = g_strstrip(g_strdup(raw));
  if (strlen(value) > max_length) {
    g_set_error(error,
                PHILATELIST_STAMP_ERROR,
                code,
                "field is too long");
    g_free(value);
    return FALSE;
  }

  *normalized = value;
  return TRUE;
}

static gboolean
normalize_stamp_input(const gchar *title,
                      const gchar *description,
                      const gchar *image_path,
                      NormalizedStampInput *normalized,
                      GError **error)
{
  GError *local_error = NULL;

  memset(normalized, 0, sizeof(*normalized));

  if (!philatelist_input_normalize(title, 255, &normalized->title, &local_error)) {
    g_set_error(error,
                PHILATELIST_STAMP_ERROR,
                PHILATELIST_STAMP_ERROR_INVALID_TITLE,
                "%s",
                local_error != NULL ? local_error->message : "invalid title");
    g_clear_error(&local_error);
    return FALSE;
  }

  if (!normalize_optional_text(description,
                               4096,
                               &normalized->description,
                               PHILATELIST_STAMP_ERROR_INVALID_DESCRIPTION,
                               error) ||
      !normalize_optional_text(image_path,
                               1024,
                               &normalized->image_path,
                               PHILATELIST_STAMP_ERROR_INVALID_IMAGE_PATH,
                               error)) {
    normalized_stamp_input_clear(normalized);
    return FALSE;
  }

  return TRUE;
}

/* 把 ORM 结果集的一行稳定地映射成领域对象，避免上层继续接触 GValue。 */
static PhilatelistStamp *
stamp_from_model_row(GdaDataModel *model,
                     gint row,
                     GError **error)
{
  const GValue *id_value = NULL;
  const GValue *collection_id_value = NULL;
  const GValue *title_value = NULL;
  const GValue *description_value = NULL;
  const GValue *image_path_value = NULL;
  PhilatelistStamp *stamp = NULL;

  id_value = gda_data_model_get_value_at(model, 0, row, error);
  collection_id_value = gda_data_model_get_value_at(model, 1, row, error);
  title_value = gda_data_model_get_value_at(model, 2, row, error);
  description_value = gda_data_model_get_value_at(model, 3, row, error);
  image_path_value = gda_data_model_get_value_at(model, 4, row, error);
  if (id_value == NULL || collection_id_value == NULL || title_value == NULL ||
      description_value == NULL || image_path_value == NULL) {
    return NULL;
  }

  stamp = g_new0(PhilatelistStamp, 1);
  stamp->id = philatelist_orm_value_as_int64(id_value);
  stamp->collection_id = philatelist_orm_value_as_int64(collection_id_value);
  stamp->title = philatelist_orm_value_dup_string(title_value);
  stamp->description = philatelist_orm_value_dup_string(description_value);
  stamp->image_path = philatelist_orm_value_dup_string(image_path_value);
  return stamp;
}

static GPtrArray *
stamp_list_from_model(GdaDataModel *model,
                      GError **error)
{
  GPtrArray *stamps = g_ptr_array_new_with_free_func((GDestroyNotify) philatelist_stamp_free);

  for (gint row = 0; row < gda_data_model_get_n_rows(model); row++) {
    PhilatelistStamp *stamp = stamp_from_model_row(model, row, error);
    if (stamp == NULL) {
      g_ptr_array_unref(stamps);
      return NULL;
    }
    g_ptr_array_add(stamps, stamp);
  }

  return stamps;
}

GQuark
philatelist_stamp_error_quark(void)
{
  return g_quark_from_static_string("philatelist-stamp-error");
}

void
philatelist_stamp_free(PhilatelistStamp *stamp)
{
  if (stamp == NULL) {
    return;
  }

  g_free(stamp->title);
  g_free(stamp->description);
  g_free(stamp->image_path);
  g_free(stamp);
}

gboolean
philatelist_stamp_create(const PhilatelistConfig *config,
                         gint64 collection_id,
                         const gchar *title,
                         const gchar *description,
                         const gchar *image_path,
                         gint64 *stamp_id,
                         GError **error)
{
  NormalizedStampInput input;
  PhilatelistOrm *orm = NULL;
  PhilatelistCollection *collection = NULL;
  GdaStatement *stmt = NULL;
  GdaSet *params = NULL;
  gint changed = 0;
  gboolean ok = FALSE;

  if (stamp_id != NULL) {
    *stamp_id = 0;
  }

  if (!normalize_stamp_input(title, description, image_path, &input, error)) {
    return FALSE;
  }

  if (!philatelist_collection_get_by_id(config, collection_id, &collection, error) || collection == NULL) {
    g_clear_error(error);
    normalized_stamp_input_clear(&input);
    g_set_error(error,
                PHILATELIST_STAMP_ERROR,
                PHILATELIST_STAMP_ERROR_COLLECTION_NOT_FOUND,
                "collection does not exist");
    return FALSE;
  }
  philatelist_collection_free(collection);

  orm = philatelist_orm_open(config, error);
  if (orm == NULL) {
    normalized_stamp_input_clear(&input);
    return FALSE;
  }

  stmt = philatelist_orm_parse_statement(orm,
                                         "INSERT INTO stamps(collection_id, title, description, image_path) "
                                         "VALUES (##collection_id::gint64, ##title::gchararray, ##description::gchararray, ##image_path::gchararray)",
                                         &params,
                                         error);
  if (stmt != NULL &&
      gda_set_set_holder_value(params, error, "collection_id", collection_id, NULL) &&
      gda_set_set_holder_value(params, error, "title", input.title, NULL) &&
      gda_set_set_holder_value(params, error, "description", input.description, NULL) &&
      gda_set_set_holder_value(params, error, "image_path", input.image_path, NULL)) {
    changed = philatelist_orm_statement_execute_non_select(orm, stmt, params, error);
  }

  if (params != NULL) {
    g_object_unref(params);
  }
  if (stmt != NULL) {
    g_object_unref(stmt);
  }

  if (changed == 1 && stamp_id != NULL) {
    GdaDataModel *model = philatelist_orm_execute_select(orm,
                                                         "SELECT id FROM stamps ORDER BY id DESC LIMIT 1",
                                                         error);
    if (model != NULL && gda_data_model_get_n_rows(model) > 0) {
      const GValue *id_value = gda_data_model_get_value_at(model, 0, 0, error);
      if (id_value != NULL) {
        *stamp_id = philatelist_orm_value_as_int64(id_value);
        ok = TRUE;
      }
      g_object_unref(model);
    } else {
      g_clear_object(&model);
    }
  } else if (changed == 1) {
    ok = TRUE;
  }

  philatelist_orm_close(orm);
  normalized_stamp_input_clear(&input);
  return ok;
}

GPtrArray *
philatelist_stamp_list_for_collection(const PhilatelistConfig *config,
                                      gint64 collection_id,
                                      GError **error)
{
  PhilatelistOrm *orm = philatelist_orm_open(config, error);
  GdaStatement *stmt = NULL;
  GdaSet *params = NULL;
  GdaDataModel *model = NULL;
  GPtrArray *stamps = NULL;

  if (orm == NULL) {
    return NULL;
  }

  stmt = philatelist_orm_parse_statement(orm,
                                         "SELECT id, collection_id, title, description, image_path "
                                         "FROM stamps WHERE collection_id = ##collection_id::gint64 ORDER BY id ASC",
                                         &params,
                                         error);
  if (stmt != NULL &&
      gda_set_set_holder_value(params, error, "collection_id", collection_id, NULL)) {
    model = philatelist_orm_statement_execute_select(orm, stmt, params, error);
  }

  if (params != NULL) {
    g_object_unref(params);
  }
  if (stmt != NULL) {
    g_object_unref(stmt);
  }

  if (model != NULL) {
    stamps = stamp_list_from_model(model, error);
    g_object_unref(model);
  }

  philatelist_orm_close(orm);
  return stamps;
}

/* 公开邮票查询要把收藏可见性一起带上，避免业务层重复做权限判断。 */
static gboolean
stamp_get_by_id_internal(const PhilatelistConfig *config,
                         gint64 stamp_id,
                         gboolean public_only,
                         PhilatelistStamp **stamp,
                         GError **error)
{
  PhilatelistOrm *orm = philatelist_orm_open(config, error);
  GdaStatement *stmt = NULL;
  GdaSet *params = NULL;
  GdaDataModel *model = NULL;
  const gchar *sql = public_only
    ? "SELECT stamps.id, stamps.collection_id, stamps.title, stamps.description, stamps.image_path "
      "FROM stamps JOIN collections ON collections.id = stamps.collection_id "
      "WHERE stamps.id = ##stamp_id::gint64 AND collections.is_public = 1 LIMIT 1"
    : "SELECT id, collection_id, title, description, image_path "
      "FROM stamps WHERE id = ##stamp_id::gint64 LIMIT 1";

  g_return_val_if_fail(stamp != NULL, FALSE);
  *stamp = NULL;

  if (orm == NULL) {
    return FALSE;
  }

  stmt = philatelist_orm_parse_statement(orm, sql, &params, error);
  if (stmt != NULL &&
      gda_set_set_holder_value(params, error, "stamp_id", stamp_id, NULL)) {
    model = philatelist_orm_statement_execute_select(orm, stmt, params, error);
  }

  if (params != NULL) {
    g_object_unref(params);
  }
  if (stmt != NULL) {
    g_object_unref(stmt);
  }

  if (model != NULL && gda_data_model_get_n_rows(model) > 0) {
    *stamp = stamp_from_model_row(model, 0, error);
    g_object_unref(model);
  } else if (model != NULL) {
    g_object_unref(model);
  }

  philatelist_orm_close(orm);
  return error == NULL || *error == NULL;
}

gboolean
philatelist_stamp_get_by_id(const PhilatelistConfig *config,
                            gint64 stamp_id,
                            PhilatelistStamp **stamp,
                            GError **error)
{
  return stamp_get_by_id_internal(config, stamp_id, FALSE, stamp, error);
}

gboolean
philatelist_stamp_get_public_by_id(const PhilatelistConfig *config,
                                   gint64 stamp_id,
                                   PhilatelistStamp **stamp,
                                   GError **error)
{
  return stamp_get_by_id_internal(config, stamp_id, TRUE, stamp, error);
}
