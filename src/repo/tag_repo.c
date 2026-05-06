#include "tag_repo.h"

gboolean
philatelist_tag_repo_find_id(PhilatelistOrm *orm,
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

  stmt = philatelist_orm_parse_statement(orm,
                                         "SELECT id FROM tags "
                                         "WHERE category = ##category::gchararray AND value = ##value::gchararray LIMIT 1",
                                         &params, error);
  if (stmt == NULL) return FALSE;

  if (!philatelist_orm_bind_string(params, "category", category, error) ||
      !philatelist_orm_bind_string(params, "value", value, error)) {
    g_object_unref(params);
    g_object_unref(stmt);
    return FALSE;
  }

  model = philatelist_orm_statement_execute_select(orm, stmt, params, error);
  g_object_unref(params);
  g_object_unref(stmt);
  if (model == NULL) return FALSE;

  if (gda_data_model_get_n_rows(model) > 0) {
    *tag_id = philatelist_orm_model_get_int64(model, 0, 0, error);
    *found = TRUE;
  }
  g_object_unref(model);
  return error == NULL || *error == NULL;
}

gboolean
philatelist_tag_repo_create(PhilatelistOrm *orm,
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

  stmt = philatelist_orm_parse_statement(orm,
                                         "INSERT INTO tags(category, value) VALUES (##category::gchararray, ##value::gchararray)",
                                         &params, error);
  if (stmt == NULL) return FALSE;

  if (!philatelist_orm_bind_string(params, "category", category, error) ||
      !philatelist_orm_bind_string(params, "value", value, error)) {
    g_object_unref(params);
    g_object_unref(stmt);
    return FALSE;
  }

  changed = philatelist_orm_statement_execute_non_select(orm, stmt, params, error);
  g_object_unref(params);
  g_object_unref(stmt);

  if (philatelist_orm_non_select_succeeded(changed) && tag_id != NULL) {
    ok = philatelist_orm_last_insert_id(orm, tag_id, error);
  } else if (philatelist_orm_non_select_succeeded(changed)) {
    ok = TRUE;
  }

  return ok;
}

gboolean
philatelist_tag_repo_stamp_has_tag(PhilatelistOrm *orm,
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

  stmt = philatelist_orm_parse_statement(orm,
                                         "SELECT 1 FROM stamp_tags "
                                         "WHERE stamp_id = ##stamp_id::gint64 AND tag_id = ##tag_id::gint64 LIMIT 1",
                                         &params, error);
  if (stmt == NULL) return FALSE;

  if (!philatelist_orm_bind_int64(params, "stamp_id", stamp_id, error) ||
      !philatelist_orm_bind_int64(params, "tag_id", tag_id, error)) {
    g_object_unref(params);
    g_object_unref(stmt);
    return FALSE;
  }

  model = philatelist_orm_statement_execute_select(orm, stmt, params, error);
  g_object_unref(params);
  g_object_unref(stmt);
  if (model == NULL) return FALSE;

  *attached = gda_data_model_get_n_rows(model) > 0;
  g_object_unref(model);
  return error == NULL || *error == NULL;
}

gint
philatelist_tag_repo_attach_to_stamp(PhilatelistOrm *orm,
                                     gint64 stamp_id,
                                     gint64 tag_id,
                                     GError **error)
{
  GdaStatement *stmt = NULL;
  GdaSet *params = NULL;
  gint changed = -1;

  g_return_val_if_fail(orm != NULL, -1);

  stmt = philatelist_orm_parse_statement(orm,
                                         "INSERT INTO stamp_tags(stamp_id, tag_id) "
                                         "VALUES (##stamp_id::gint64, ##tag_id::gint64)",
                                         &params, error);
  if (stmt == NULL) return -1;

  if (!philatelist_orm_bind_int64(params, "stamp_id", stamp_id, error) ||
      !philatelist_orm_bind_int64(params, "tag_id", tag_id, error)) {
    g_object_unref(params);
    g_object_unref(stmt);
    return -1;
  }

  changed = philatelist_orm_statement_execute_non_select(orm, stmt, params, error);
  g_object_unref(params);
  g_object_unref(stmt);
  return changed;
}

static PhilatelistTag *
tag_from_model_row(GdaDataModel *model, gint row, GError **error)
{
  PhilatelistTag *tag = g_new0(PhilatelistTag, 1);
  tag->id = philatelist_orm_model_get_int64(model, 0, row, error);
  tag->category = philatelist_orm_model_dup_string(model, 1, row, error);
  tag->value = philatelist_orm_model_dup_string(model, 2, row, error);
  if (error != NULL && *error != NULL) { philatelist_tag_free(tag); return NULL; }
  return tag;
}

GPtrArray *
philatelist_tag_repo_list_for_stamp(PhilatelistOrm *orm,
                                    gint64 stamp_id,
                                    GError **error)
{
  GdaStatement *stmt = NULL;
  GdaSet *params = NULL;
  GdaDataModel *model = NULL;
  GPtrArray *tags = NULL;

  g_return_val_if_fail(orm != NULL, NULL);

  stmt = philatelist_orm_parse_statement(orm,
                                         "SELECT tags.id, tags.category, tags.value "
                                         "FROM tags JOIN stamp_tags ON stamp_tags.tag_id = tags.id "
                                         "WHERE stamp_tags.stamp_id = ##stamp_id::gint64 "
                                         "ORDER BY tags.category ASC, tags.value ASC",
                                         &params, error);
  if (stmt == NULL) return NULL;

  if (!philatelist_orm_bind_int64(params, "stamp_id", stamp_id, error)) {
    g_object_unref(params);
    g_object_unref(stmt);
    return NULL;
  }

  model = philatelist_orm_statement_execute_select(orm, stmt, params, error);
  g_object_unref(params);
  g_object_unref(stmt);

  if (model != NULL) {
    tags = g_ptr_array_new_with_free_func((GDestroyNotify) philatelist_tag_free);
    for (gint row = 0; row < gda_data_model_get_n_rows(model); row++) {
      PhilatelistTag *tag = tag_from_model_row(model, row, error);
      if (tag == NULL) { g_ptr_array_unref(tags); g_object_unref(model); return NULL; }
      g_ptr_array_add(tags, tag);
    }
    g_object_unref(model);
  }

  return tags;
}

GPtrArray *
philatelist_tag_repo_list_all(PhilatelistOrm *orm, GError **error)
{
  GdaDataModel *model = NULL;
  GPtrArray *tags = NULL;

  g_return_val_if_fail(orm != NULL, NULL);

  model = philatelist_orm_execute_select(orm,
                                         "SELECT id, category, value FROM tags ORDER BY category ASC, value ASC",
                                         error);
  if (model != NULL) {
    tags = g_ptr_array_new_with_free_func((GDestroyNotify) philatelist_tag_free);
    for (gint row = 0; row < gda_data_model_get_n_rows(model); row++) {
      PhilatelistTag *tag = tag_from_model_row(model, row, error);
      if (tag == NULL) { g_ptr_array_unref(tags); g_object_unref(model); return NULL; }
      g_ptr_array_add(tags, tag);
    }
    g_object_unref(model);
  }

  return tags;
}

static PhilatelistStamp *
stamp_from_model_row(GdaDataModel *model, gint row, GError **error)
{
  PhilatelistStamp *stamp = g_new0(PhilatelistStamp, 1);
  stamp->id = philatelist_orm_model_get_int64(model, 0, row, error);
  stamp->collection_id = philatelist_orm_model_get_int64(model, 1, row, error);
  stamp->title = philatelist_orm_model_dup_string(model, 2, row, error);
  stamp->description = philatelist_orm_model_dup_string(model, 3, row, error);
  stamp->image_path = philatelist_orm_model_dup_string(model, 4, row, error);
  if (error != NULL && *error != NULL) { philatelist_stamp_free(stamp); return NULL; }
  return stamp;
}

GPtrArray *
philatelist_tag_repo_list_public_stamps(PhilatelistOrm *orm,
                                        const gchar *category,
                                        const gchar *value,
                                        GError **error)
{
  GdaStatement *stmt = NULL;
  GdaSet *params = NULL;
  GdaDataModel *model = NULL;
  GPtrArray *stamps = NULL;

  g_return_val_if_fail(orm != NULL, NULL);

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
                                         &params, error);
  if (stmt == NULL) return NULL;

  if (!philatelist_orm_bind_string(params, "category", category, error) ||
      !philatelist_orm_bind_string(params, "value", value, error)) {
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
      if (stamp == NULL) { g_ptr_array_unref(stamps); g_object_unref(model); return NULL; }
      g_ptr_array_add(stamps, stamp);
    }
    g_object_unref(model);
  }

  return stamps;
}
