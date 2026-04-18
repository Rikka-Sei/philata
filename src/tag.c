#include "philatelist/tag.h"

#include "philatelist/input.h"
#include "philatelist/orm.h"

typedef struct {
  gchar *category;
  gchar *value;
} NormalizedTagInput;

static void
normalized_tag_input_clear(NormalizedTagInput *input)
{
  if (input == NULL) {
    return;
  }

  g_free(input->category);
  g_free(input->value);
}

static gboolean
tag_fragment_valid(const gchar *value)
{
  if (value == NULL || value[0] == '\0') {
    return FALSE;
  }

  for (const gchar *cursor = value; *cursor != '\0'; cursor++) {
    if (!(g_ascii_islower(*cursor) || g_ascii_isdigit(*cursor) || *cursor == '-')) {
      return FALSE;
    }
  }

  return TRUE;
}

static gboolean
normalize_tag_input(const gchar *category,
                    const gchar *value,
                    NormalizedTagInput *normalized,
                    GError **error)
{
  GError *local_error = NULL;

  memset(normalized, 0, sizeof(*normalized));

  if (!philatelist_input_normalize(category, 128, &normalized->category, &local_error)) {
    g_set_error(error,
                PHILATELIST_TAG_ERROR,
                PHILATELIST_TAG_ERROR_INVALID_CATEGORY,
                "%s",
                local_error != NULL ? local_error->message : "invalid category");
    g_clear_error(&local_error);
    return FALSE;
  }

  if (!tag_fragment_valid(normalized->category)) {
    g_set_error(error,
                PHILATELIST_TAG_ERROR,
                PHILATELIST_TAG_ERROR_INVALID_CATEGORY,
                "category must only contain lowercase letters, digits, and hyphens");
    normalized_tag_input_clear(normalized);
    return FALSE;
  }

  if (!philatelist_input_normalize(value, 255, &normalized->value, &local_error)) {
    g_set_error(error,
                PHILATELIST_TAG_ERROR,
                PHILATELIST_TAG_ERROR_INVALID_VALUE,
                "%s",
                local_error != NULL ? local_error->message : "invalid value");
    g_clear_error(&local_error);
    normalized_tag_input_clear(normalized);
    return FALSE;
  }

  if (!tag_fragment_valid(normalized->value)) {
    g_set_error(error,
                PHILATELIST_TAG_ERROR,
                PHILATELIST_TAG_ERROR_INVALID_VALUE,
                "value must only contain lowercase letters, digits, and hyphens");
    normalized_tag_input_clear(normalized);
    return FALSE;
  }

  return TRUE;
}

static PhilatelistTag *
tag_from_model_row(GdaDataModel *model,
                   gint row,
                   GError **error)
{
  const GValue *id_value = NULL;
  const GValue *category_value = NULL;
  const GValue *tag_value = NULL;
  PhilatelistTag *tag = NULL;

  id_value = gda_data_model_get_value_at(model, 0, row, error);
  category_value = gda_data_model_get_value_at(model, 1, row, error);
  tag_value = gda_data_model_get_value_at(model, 2, row, error);
  if (id_value == NULL || category_value == NULL || tag_value == NULL) {
    return NULL;
  }

  tag = g_new0(PhilatelistTag, 1);
  tag->id = philatelist_orm_value_as_int64(id_value);
  tag->category = philatelist_orm_value_dup_string(category_value);
  tag->value = philatelist_orm_value_dup_string(tag_value);
  return tag;
}

static GPtrArray *
tag_list_from_model(GdaDataModel *model,
                    GError **error)
{
  GPtrArray *tags = g_ptr_array_new_with_free_func((GDestroyNotify) philatelist_tag_free);

  for (gint row = 0; row < gda_data_model_get_n_rows(model); row++) {
    PhilatelistTag *tag = tag_from_model_row(model, row, error);
    if (tag == NULL) {
      g_ptr_array_unref(tags);
      return NULL;
    }
    g_ptr_array_add(tags, tag);
  }

  return tags;
}

/* 标签浏览页依赖邮票对象，这里统一做结果集到领域对象的映射。 */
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

static gboolean
find_tag_id(PhilatelistOrm *orm,
            const gchar *category,
            const gchar *value,
            gint64 *tag_id,
            GError **error)
{
  GdaStatement *stmt = NULL;
  GdaSet *params = NULL;
  GdaDataModel *model = NULL;

  *tag_id = 0;

  stmt = philatelist_orm_parse_statement(orm,
                                         "SELECT id FROM tags "
                                         "WHERE category = ##category::gchararray AND value = ##value::gchararray LIMIT 1",
                                         &params,
                                         error);
  if (stmt == NULL) {
    return FALSE;
  }

  if (!gda_set_set_holder_value(params, error, "category", category, NULL) ||
      !gda_set_set_holder_value(params, error, "value", value, NULL)) {
    g_object_unref(params);
    g_object_unref(stmt);
    return FALSE;
  }

  model = philatelist_orm_statement_execute_select(orm, stmt, params, error);
  g_object_unref(params);
  g_object_unref(stmt);
  if (model == NULL) {
    return FALSE;
  }

  if (gda_data_model_get_n_rows(model) > 0) {
    const GValue *id_value = gda_data_model_get_value_at(model, 0, 0, error);
    if (id_value != NULL) {
      *tag_id = philatelist_orm_value_as_int64(id_value);
    }
  }

  g_object_unref(model);
  return error == NULL || *error == NULL;
}

static gboolean
tag_attached_to_stamp(PhilatelistOrm *orm,
                      gint64 stamp_id,
                      gint64 tag_id,
                      gboolean *attached,
                      GError **error)
{
  GdaStatement *stmt = NULL;
  GdaSet *params = NULL;
  GdaDataModel *model = NULL;

  *attached = FALSE;

  stmt = philatelist_orm_parse_statement(orm,
                                         "SELECT 1 FROM stamp_tags "
                                         "WHERE stamp_id = ##stamp_id::gint64 AND tag_id = ##tag_id::gint64 LIMIT 1",
                                         &params,
                                         error);
  if (stmt == NULL) {
    return FALSE;
  }

  if (!gda_set_set_holder_value(params, error, "stamp_id", stamp_id, NULL) ||
      !gda_set_set_holder_value(params, error, "tag_id", tag_id, NULL)) {
    g_object_unref(params);
    g_object_unref(stmt);
    return FALSE;
  }

  model = philatelist_orm_statement_execute_select(orm, stmt, params, error);
  g_object_unref(params);
  g_object_unref(stmt);
  if (model == NULL) {
    return FALSE;
  }

  *attached = gda_data_model_get_n_rows(model) > 0;
  g_object_unref(model);
  return error == NULL || *error == NULL;
}

GQuark
philatelist_tag_error_quark(void)
{
  return g_quark_from_static_string("philatelist-tag-error");
}

void
philatelist_tag_free(PhilatelistTag *tag)
{
  if (tag == NULL) {
    return;
  }

  g_free(tag->category);
  g_free(tag->value);
  g_free(tag);
}

gboolean
philatelist_tag_attach_to_stamp(const PhilatelistConfig *config,
                                gint64 stamp_id,
                                const gchar *category,
                                const gchar *value,
                                gint64 *tag_id,
                                GError **error)
{
  NormalizedTagInput normalized;
  PhilatelistOrm *orm = NULL;
  PhilatelistStamp *stamp = NULL;
  GdaStatement *stmt = NULL;
  GdaSet *params = NULL;
  gint64 resolved_tag_id = 0;
  gboolean already_attached = FALSE;
  gboolean ok = FALSE;

  if (tag_id != NULL) {
    *tag_id = 0;
  }

  if (!normalize_tag_input(category, value, &normalized, error)) {
    return FALSE;
  }

  if (!philatelist_stamp_get_by_id(config, stamp_id, &stamp, error) || stamp == NULL) {
    g_clear_error(error);
    normalized_tag_input_clear(&normalized);
    g_set_error(error,
                PHILATELIST_TAG_ERROR,
                PHILATELIST_TAG_ERROR_STAMP_NOT_FOUND,
                "stamp does not exist");
    return FALSE;
  }
  philatelist_stamp_free(stamp);

  orm = philatelist_orm_open(config, error);
  if (orm == NULL) {
    normalized_tag_input_clear(&normalized);
    return FALSE;
  }

  if (!find_tag_id(orm, normalized.category, normalized.value, &resolved_tag_id, error)) {
    philatelist_orm_close(orm);
    normalized_tag_input_clear(&normalized);
    return FALSE;
  }

  if (resolved_tag_id == 0) {
    stmt = philatelist_orm_parse_statement(orm,
                                           "INSERT INTO tags(category, value) VALUES (##category::gchararray, ##value::gchararray)",
                                           &params,
                                           error);
    if (stmt != NULL &&
        gda_set_set_holder_value(params, error, "category", normalized.category, NULL) &&
        gda_set_set_holder_value(params, error, "value", normalized.value, NULL) &&
        philatelist_orm_non_select_succeeded(
          philatelist_orm_statement_execute_non_select(orm, stmt, params, error)) &&
        find_tag_id(orm, normalized.category, normalized.value, &resolved_tag_id, error)) {
      ok = TRUE;
    }

    if (params != NULL) {
      g_object_unref(params);
      params = NULL;
    }
    if (stmt != NULL) {
      g_object_unref(stmt);
      stmt = NULL;
    }

    if (!ok) {
      philatelist_orm_close(orm);
      normalized_tag_input_clear(&normalized);
      return FALSE;
    }
  }

  if (!tag_attached_to_stamp(orm, stamp_id, resolved_tag_id, &already_attached, error)) {
    philatelist_orm_close(orm);
    normalized_tag_input_clear(&normalized);
    return FALSE;
  }

  if (already_attached) {
    ok = TRUE;
  } else {
    stmt = philatelist_orm_parse_statement(orm,
                                           "INSERT INTO stamp_tags(stamp_id, tag_id) "
                                           "VALUES (##stamp_id::gint64, ##tag_id::gint64)",
                                           &params,
                                           error);
    if (stmt != NULL &&
        gda_set_set_holder_value(params, error, "stamp_id", stamp_id, NULL) &&
        gda_set_set_holder_value(params, error, "tag_id", resolved_tag_id, NULL) &&
        philatelist_orm_statement_execute_non_select(orm, stmt, params, error) == 1) {
      ok = TRUE;
    }
  }

  if (params != NULL) {
    g_object_unref(params);
  }
  if (stmt != NULL) {
    g_object_unref(stmt);
  }
  philatelist_orm_close(orm);
  normalized_tag_input_clear(&normalized);

  if (ok && tag_id != NULL) {
    *tag_id = resolved_tag_id;
  }

  return ok;
}

GPtrArray *
philatelist_tag_list_for_stamp(const PhilatelistConfig *config,
                               gint64 stamp_id,
                               GError **error)
{
  PhilatelistOrm *orm = philatelist_orm_open(config, error);
  GdaStatement *stmt = NULL;
  GdaSet *params = NULL;
  GdaDataModel *model = NULL;
  GPtrArray *tags = NULL;

  if (orm == NULL) {
    return NULL;
  }

  stmt = philatelist_orm_parse_statement(orm,
                                         "SELECT tags.id, tags.category, tags.value "
                                         "FROM tags JOIN stamp_tags ON stamp_tags.tag_id = tags.id "
                                         "WHERE stamp_tags.stamp_id = ##stamp_id::gint64 "
                                         "ORDER BY tags.category ASC, tags.value ASC",
                                         &params,
                                         error);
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

  if (model != NULL) {
    tags = tag_list_from_model(model, error);
    g_object_unref(model);
  }

  philatelist_orm_close(orm);
  return tags;
}

GPtrArray *
philatelist_tag_list_all(const PhilatelistConfig *config,
                         GError **error)
{
  PhilatelistOrm *orm = philatelist_orm_open(config, error);
  GdaDataModel *model = NULL;
  GPtrArray *tags = NULL;

  if (orm == NULL) {
    return NULL;
  }

  model = philatelist_orm_execute_select(orm,
                                         "SELECT id, category, value FROM tags ORDER BY category ASC, value ASC",
                                         error);
  if (model != NULL) {
    tags = tag_list_from_model(model, error);
    g_object_unref(model);
  }

  philatelist_orm_close(orm);
  return tags;
}

gboolean
philatelist_tag_find(const PhilatelistConfig *config,
                     const gchar *category,
                     const gchar *value,
                     PhilatelistTag **tag,
                     GError **error)
{
  NormalizedTagInput normalized;
  PhilatelistOrm *orm = NULL;
  gint64 tag_id = 0;

  g_return_val_if_fail(tag != NULL, FALSE);
  *tag = NULL;

  if (!normalize_tag_input(category, value, &normalized, error)) {
    return FALSE;
  }

  orm = philatelist_orm_open(config, error);
  if (orm == NULL) {
    normalized_tag_input_clear(&normalized);
    return FALSE;
  }

  if (find_tag_id(orm, normalized.category, normalized.value, &tag_id, error) && tag_id != 0) {
    *tag = g_new0(PhilatelistTag, 1);
    (*tag)->id = tag_id;
    (*tag)->category = g_strdup(normalized.category);
    (*tag)->value = g_strdup(normalized.value);
  }

  philatelist_orm_close(orm);
  normalized_tag_input_clear(&normalized);
  return error == NULL || *error == NULL;
}

GPtrArray *
philatelist_tag_list_public_stamps(const PhilatelistConfig *config,
                                   const gchar *category,
                                   const gchar *value,
                                   GError **error)
{
  NormalizedTagInput normalized;
  PhilatelistOrm *orm = NULL;
  GdaStatement *stmt = NULL;
  GdaSet *params = NULL;
  GdaDataModel *model = NULL;
  GPtrArray *stamps = NULL;

  if (!normalize_tag_input(category, value, &normalized, error)) {
    return NULL;
  }

  orm = philatelist_orm_open(config, error);
  if (orm == NULL) {
    normalized_tag_input_clear(&normalized);
    return NULL;
  }

  stmt = philatelist_orm_parse_statement(orm,
                                         "SELECT stamps.id, stamps.collection_id, stamps.title, stamps.description, stamps.image_path "
                                         "FROM stamps "
                                         "JOIN collections ON collections.id = stamps.collection_id "
                                         "JOIN stamp_tags ON stamp_tags.stamp_id = stamps.id "
                                         "JOIN tags ON tags.id = stamp_tags.tag_id "
                                         "WHERE collections.is_public = 1 "
                                         "  AND tags.category = ##category::gchararray "
                                         "  AND tags.value = ##value::gchararray "
                                         "ORDER BY stamps.id ASC",
                                         &params,
                                         error);
  if (stmt != NULL &&
      gda_set_set_holder_value(params, error, "category", normalized.category, NULL) &&
      gda_set_set_holder_value(params, error, "value", normalized.value, NULL)) {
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
  normalized_tag_input_clear(&normalized);
  return stamps;
}
