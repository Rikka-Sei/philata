#include "tag_repo.h"

gboolean
philata_tag_repo_find_id(PhilataOrm *orm,
                             const gchar *category,
                             const gchar *value,
                             gint64 *tag_id,
                             gboolean *found,
                             GError **error)
{
  GdaStatement *stmt = NULL;
  GdaSet *params = NULL;
  GdaDataModel *model = NULL;

  g_return_val_if_fail(orm != NULL, FALSE);
  g_return_val_if_fail(tag_id != NULL, FALSE);
  g_return_val_if_fail(found != NULL, FALSE);

  *tag_id = 0;
  *found = FALSE;

  stmt = philata_orm_parse_statement(orm,
                                         "SELECT id FROM tags "
                                         "WHERE category = ##category::gchararray AND value = ##value::gchararray LIMIT 1",
                                         &params, error);
  if (stmt == NULL) return FALSE;

  if (!philata_orm_bind_string(params, "category", category, error) ||
      !philata_orm_bind_string(params, "value", value, error)) {
    g_object_unref(params);
    g_object_unref(stmt);
    return FALSE;
  }

  model = philata_orm_statement_execute_select(orm, stmt, params, error);
  g_object_unref(params);
  g_object_unref(stmt);
  if (model == NULL) return FALSE;

  if (gda_data_model_get_n_rows(model) > 0) {
    *tag_id = philata_orm_model_get_int64(model, 0, 0, error);
    *found = TRUE;
  }
  g_object_unref(model);
  return error == NULL || *error == NULL;
}

gboolean
philata_tag_repo_create(PhilataOrm *orm,
                            const gchar *category,
                            const gchar *value,
                            gint64 *tag_id,
                            GError **error)
{
  GdaStatement *stmt = NULL;
  GdaSet *params = NULL;
  gint changed = 0;
  gboolean ok = FALSE;

  g_return_val_if_fail(orm != NULL, FALSE);
  if (tag_id != NULL) *tag_id = 0;

  stmt = philata_orm_parse_statement(orm,
                                         "INSERT INTO tags(category, value) VALUES (##category::gchararray, ##value::gchararray)",
                                         &params, error);
  if (stmt == NULL) return FALSE;

  if (!philata_orm_bind_string(params, "category", category, error) ||
      !philata_orm_bind_string(params, "value", value, error)) {
    g_object_unref(params);
    g_object_unref(stmt);
    return FALSE;
  }

  changed = philata_orm_statement_execute_non_select(orm, stmt, params, error);
  g_object_unref(params);
  g_object_unref(stmt);

  if (philata_orm_non_select_succeeded(changed) && tag_id != NULL) {
    ok = philata_orm_last_insert_id(orm, tag_id, error);
  } else if (philata_orm_non_select_succeeded(changed)) {
    ok = TRUE;
  }

  return ok;
}

gboolean
philata_tag_repo_stamp_has_tag(PhilataOrm *orm,
                                   gint64 stamp_id,
                                   gint64 tag_id,
                                   gboolean *attached,
                                   GError **error)
{
  GdaStatement *stmt = NULL;
  GdaSet *params = NULL;
  GdaDataModel *model = NULL;

  g_return_val_if_fail(orm != NULL, FALSE);
  g_return_val_if_fail(attached != NULL, FALSE);
  *attached = FALSE;

  stmt = philata_orm_parse_statement(orm,
                                         "SELECT 1 FROM stamp_tags "
                                         "WHERE stamp_id = ##stamp_id::gint64 AND tag_id = ##tag_id::gint64 LIMIT 1",
                                         &params, error);
  if (stmt == NULL) return FALSE;

  if (!philata_orm_bind_int64(params, "stamp_id", stamp_id, error) ||
      !philata_orm_bind_int64(params, "tag_id", tag_id, error)) {
    g_object_unref(params);
    g_object_unref(stmt);
    return FALSE;
  }

  model = philata_orm_statement_execute_select(orm, stmt, params, error);
  g_object_unref(params);
  g_object_unref(stmt);
  if (model == NULL) return FALSE;

  *attached = gda_data_model_get_n_rows(model) > 0;
  g_object_unref(model);
  return error == NULL || *error == NULL;
}

gint
philata_tag_repo_attach_to_stamp(PhilataOrm *orm,
                                     gint64 stamp_id,
                                     gint64 tag_id,
                                     GError **error)
{
  GdaStatement *stmt = NULL;
  GdaSet *params = NULL;
  gint changed = -1;

  g_return_val_if_fail(orm != NULL, -1);

  stmt = philata_orm_parse_statement(orm,
                                         "INSERT INTO stamp_tags(stamp_id, tag_id) "
                                         "VALUES (##stamp_id::gint64, ##tag_id::gint64)",
                                         &params, error);
  if (stmt == NULL) return -1;

  if (!philata_orm_bind_int64(params, "stamp_id", stamp_id, error) ||
      !philata_orm_bind_int64(params, "tag_id", tag_id, error)) {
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
philata_tag_repo_detach_from_stamp(PhilataOrm *orm,
                                       gint64 stamp_id,
                                       gint64 tag_id,
                                       GError **error)
{
  GdaStatement *stmt = NULL;
  GdaSet *params = NULL;
  gint changed = -1;

  g_return_val_if_fail(orm != NULL, -1);

  /* 仅删除邮票与标签的关联记录；tags 表中的标签本身保留，
   * 因为它可能仍被其它邮票引用。 */
  stmt = philata_orm_parse_statement(orm,
                                         "DELETE FROM stamp_tags "
                                         "WHERE stamp_id = ##stamp_id::gint64 AND tag_id = ##tag_id::gint64",
                                         &params, error);
  if (stmt == NULL) return -1;

  if (!philata_orm_bind_int64(params, "stamp_id", stamp_id, error) ||
      !philata_orm_bind_int64(params, "tag_id", tag_id, error)) {
    g_object_unref(params);
    g_object_unref(stmt);
    return -1;
  }

  changed = philata_orm_statement_execute_non_select(orm, stmt, params, error);
  g_object_unref(params);
  g_object_unref(stmt);
  return changed;
}

static PhilataTag *
tag_from_model_row(GdaDataModel *model, gint row, GError **error)
{
  PhilataTag *tag = g_new0(PhilataTag, 1);
  tag->id = philata_orm_model_get_int64(model, 0, row, error);
  tag->category = philata_orm_model_dup_string(model, 1, row, error);
  tag->value = philata_orm_model_dup_string(model, 2, row, error);
  if (error != NULL && *error != NULL) { philata_tag_free(tag); return NULL; }
  return tag;
}

GPtrArray *
philata_tag_repo_list_for_stamp(PhilataOrm *orm,
                                    gint64 stamp_id,
                                    GError **error)
{
  GdaStatement *stmt = NULL;
  GdaSet *params = NULL;
  GdaDataModel *model = NULL;
  GPtrArray *tags = NULL;

  g_return_val_if_fail(orm != NULL, NULL);

  stmt = philata_orm_parse_statement(orm,
                                         "SELECT tags.id, tags.category, tags.value "
                                         "FROM tags JOIN stamp_tags ON stamp_tags.tag_id = tags.id "
                                         "WHERE stamp_tags.stamp_id = ##stamp_id::gint64 "
                                         "ORDER BY tags.category ASC, tags.value ASC",
                                         &params, error);
  if (stmt == NULL) return NULL;

  if (!philata_orm_bind_int64(params, "stamp_id", stamp_id, error)) {
    g_object_unref(params);
    g_object_unref(stmt);
    return NULL;
  }

  model = philata_orm_statement_execute_select(orm, stmt, params, error);
  g_object_unref(params);
  g_object_unref(stmt);

  if (model != NULL) {
    tags = g_ptr_array_new_with_free_func((GDestroyNotify) philata_tag_free);
    for (gint row = 0; row < gda_data_model_get_n_rows(model); row++) {
      PhilataTag *tag = tag_from_model_row(model, row, error);
      if (tag == NULL) { g_ptr_array_unref(tags); g_object_unref(model); return NULL; }
      g_ptr_array_add(tags, tag);
    }
    g_object_unref(model);
  }

  return tags;
}

GPtrArray *
philata_tag_repo_list_all(PhilataOrm *orm, GError **error)
{
  GdaDataModel *model = NULL;
  GPtrArray *tags = NULL;

  g_return_val_if_fail(orm != NULL, NULL);

  model = philata_orm_execute_select(orm,
                                         "SELECT id, category, value FROM tags ORDER BY category ASC, value ASC",
                                         error);
  if (model != NULL) {
    tags = g_ptr_array_new_with_free_func((GDestroyNotify) philata_tag_free);
    for (gint row = 0; row < gda_data_model_get_n_rows(model); row++) {
      PhilataTag *tag = tag_from_model_row(model, row, error);
      if (tag == NULL) { g_ptr_array_unref(tags); g_object_unref(model); return NULL; }
      g_ptr_array_add(tags, tag);
    }
    g_object_unref(model);
  }

  return tags;
}

static PhilataStamp *
stamp_from_model_row(GdaDataModel *model, gint row, GError **error)
{
  PhilataStamp *stamp = g_new0(PhilataStamp, 1);
  stamp->id = philata_orm_model_get_int64(model, 0, row, error);
  stamp->collection_id = philata_orm_model_get_int64(model, 1, row, error);
  stamp->title = philata_orm_model_dup_string(model, 2, row, error);
  stamp->description = philata_orm_model_dup_string(model, 3, row, error);
  stamp->image_path = philata_orm_model_dup_string(model, 4, row, error);
  if (error != NULL && *error != NULL) { philata_stamp_free(stamp); return NULL; }
  return stamp;
}

GPtrArray *
philata_tag_repo_list_public_stamps(PhilataOrm *orm,
                                        const gchar *category,
                                        const gchar *value,
                                        GError **error)
{
  GdaStatement *stmt = NULL;
  GdaSet *params = NULL;
  GdaDataModel *model = NULL;
  GPtrArray *stamps = NULL;

  g_return_val_if_fail(orm != NULL, NULL);

  stmt = philata_orm_parse_statement(orm,
                                         "SELECT stamps.id, stamps.collection_id, stamps.title, stamps.description, stamps.image_path "
                                         "FROM stamps "
                                         "JOIN collections ON collections.id = stamps.collection_id "
                                         "JOIN stamp_tags ON stamp_tags.stamp_id = stamps.id "
                                         "JOIN tags ON tags.id = stamp_tags.tag_id "
                                         "WHERE collections.is_public = 1 "
                                         "  AND tags.category = ##category::gchararray "
                                         "  AND tags.value = ##value::gchararray "
                                         "ORDER BY stamps.id ASC",
                                         &params, error);
  if (stmt == NULL) return NULL;

  if (!philata_orm_bind_string(params, "category", category, error) ||
      !philata_orm_bind_string(params, "value", value, error)) {
    g_object_unref(params);
    g_object_unref(stmt);
    return NULL;
  }

  model = philata_orm_statement_execute_select(orm, stmt, params, error);
  g_object_unref(params);
  g_object_unref(stmt);

  if (model != NULL) {
    stamps = g_ptr_array_new_with_free_func((GDestroyNotify) philata_stamp_free);
    for (gint row = 0; row < gda_data_model_get_n_rows(model); row++) {
      PhilataStamp *stamp = stamp_from_model_row(model, row, error);
      if (stamp == NULL) { g_ptr_array_unref(stamps); g_object_unref(model); return NULL; }
      g_ptr_array_add(stamps, stamp);
    }
    g_object_unref(model);
  }

  return stamps;
}
