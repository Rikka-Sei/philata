#include "collection_repo.h"

static PhilatelistCollection *
collection_from_model_row(GdaDataModel *model, gint row, GError **error)
{
  PhilatelistCollection *c = g_new0(PhilatelistCollection, 1);
  c->id = philatelist_orm_model_get_int64(model, 0, row, error);
  c->slug = philatelist_orm_model_dup_string(model, 1, row, error);
  c->title = philatelist_orm_model_dup_string(model, 2, row, error);
  c->description = philatelist_orm_model_dup_string(model, 3, row, error);
  c->is_public = philatelist_orm_model_get_int64(model, 4, row, error) != 0;
  if (error != NULL && *error != NULL) { philatelist_collection_free(c); return NULL; }
  return c;
}

static PhilatelistCollectionRevision *
revision_from_model_row(GdaDataModel *model, gint row, GError **error)
{
  PhilatelistCollectionRevision *r = g_new0(PhilatelistCollectionRevision, 1);
  r->id = philatelist_orm_model_get_int64(model, 0, row, error);
  r->collection_id = philatelist_orm_model_get_int64(model, 1, row, error);
  r->slug = philatelist_orm_model_dup_string(model, 2, row, error);
  r->title = philatelist_orm_model_dup_string(model, 3, row, error);
  r->description = philatelist_orm_model_dup_string(model, 4, row, error);
  r->is_public = philatelist_orm_model_get_int64(model, 5, row, error) != 0;
  r->revision_action = philatelist_orm_model_dup_string(model, 6, row, error);
  r->recorded_at = philatelist_orm_model_dup_string(model, 7, row, error);
  if (error != NULL && *error != NULL) { philatelist_collection_revision_free(r); return NULL; }
  return r;
}

gboolean
philatelist_collection_repo_create(PhilatelistOrm *orm, const gchar *slug, const gchar *title,
                                   const gchar *description, gboolean is_public,
                                   gint64 *collection_id, GError **error)
{
  GdaStatement *stmt; GdaSet *params; gint changed;
  g_return_val_if_fail(orm != NULL, FALSE);
  if (collection_id != NULL) *collection_id = 0;
  stmt = philatelist_orm_parse_statement(orm,
    "INSERT INTO collections(slug, title, description, is_public) "
    "VALUES (##slug::gchararray, ##title::gchararray, ##description::gchararray, ##is_public::gint)",
    &params, error);
  if (stmt == NULL) return FALSE;
  if (!philatelist_orm_bind_string(params, "slug", slug, error) ||
      !philatelist_orm_bind_string(params, "title", title, error) ||
      !philatelist_orm_bind_string(params, "description", description ? description : "", error) ||
      !philatelist_orm_bind_int(params, "is_public", is_public ? 1 : 0, error)) {
    g_object_unref(params); g_object_unref(stmt); return FALSE;
  }
  changed = philatelist_orm_statement_execute_non_select(orm, stmt, params, error);
  g_object_unref(params); g_object_unref(stmt);
  if (changed == 1 && collection_id != NULL) return philatelist_orm_last_insert_id(orm, collection_id, error);
  return changed == 1;
}

gint philatelist_collection_repo_update(PhilatelistOrm *orm, gint64 id, const gchar *slug,
                                        const gchar *title, const gchar *description,
                                        gboolean is_public, GError **error)
{
  GdaStatement *stmt; GdaSet *params; gint changed = -1;
  g_return_val_if_fail(orm != NULL, -1);
  stmt = philatelist_orm_parse_statement(orm,
    "UPDATE collections SET slug = ##slug::gchararray, title = ##title::gchararray, "
    "description = ##description::gchararray, is_public = ##is_public::gint WHERE id = ##id::gint64",
    &params, error);
  if (stmt == NULL) return -1;
  if (!philatelist_orm_bind_string(params, "slug", slug, error) ||
      !philatelist_orm_bind_string(params, "title", title, error) ||
      !philatelist_orm_bind_string(params, "description", description ? description : "", error) ||
      !philatelist_orm_bind_int(params, "is_public", is_public ? 1 : 0, error) ||
      !philatelist_orm_bind_int64(params, "id", id, error)) {
    g_object_unref(params); g_object_unref(stmt); return -1;
  }
  changed = philatelist_orm_statement_execute_non_select(orm, stmt, params, error);
  g_object_unref(params); g_object_unref(stmt);
  return changed;
}

gboolean philatelist_collection_repo_delete_stamps_and_tags(PhilatelistOrm *orm,
                                                            gint64 collection_id, GError **error)
{
  const gchar *sqls[] = {
    "DELETE FROM stamp_tags WHERE stamp_id IN (SELECT id FROM stamps WHERE collection_id = ##collection_id::gint64)",
    "DELETE FROM stamps WHERE collection_id = ##collection_id::gint64",
  };
  for (guint i = 0; i < G_N_ELEMENTS(sqls); i++) {
    GdaStatement *stmt; GdaSet *params; gint changed;
    stmt = philatelist_orm_parse_statement(orm, sqls[i], &params, error);
    if (stmt == NULL) return FALSE;
    if (!philatelist_orm_bind_int64(params, "collection_id", collection_id, error)) {
      g_object_unref(params); g_object_unref(stmt); return FALSE;
    }
    changed = philatelist_orm_statement_execute_non_select(orm, stmt, params, error);
    g_object_unref(params); g_object_unref(stmt);
    if (!philatelist_orm_non_select_succeeded(changed)) return FALSE;
  }
  return TRUE;
}

gint philatelist_collection_repo_delete_by_id(PhilatelistOrm *orm,
                                              gint64 collection_id, GError **error)
{
  GdaStatement *stmt; GdaSet *params; gint changed = -1;
  g_return_val_if_fail(orm != NULL, -1);
  stmt = philatelist_orm_parse_statement(orm,
    "DELETE FROM collections WHERE id = ##collection_id::gint64", &params, error);
  if (stmt == NULL) return -1;
  if (!philatelist_orm_bind_int64(params, "collection_id", collection_id, error)) {
    g_object_unref(params); g_object_unref(stmt); return -1;
  }
  changed = philatelist_orm_statement_execute_non_select(orm, stmt, params, error);
  g_object_unref(params); g_object_unref(stmt);
  return changed;
}

gboolean philatelist_collection_repo_record_revision(PhilatelistOrm *orm,
                                                     const PhilatelistCollection *collection,
                                                     const gchar *revision_action, GError **error)
{
  GdaStatement *stmt; GdaSet *params; gint changed = -1;
  g_return_val_if_fail(orm != NULL, FALSE);
  stmt = philatelist_orm_parse_statement(orm,
    "INSERT INTO collection_revisions(collection_id, slug, title, description, is_public, revision_action, recorded_at) "
    "VALUES (##collection_id::gint64, ##slug::gchararray, ##title::gchararray, "
    "##description::gchararray, ##is_public::gint, ##revision_action::gchararray, CURRENT_TIMESTAMP)",
    &params, error);
  if (stmt == NULL) return FALSE;
  if (!philatelist_orm_bind_int64(params, "collection_id", collection ? collection->id : 0, error) ||
      !philatelist_orm_bind_string(params, "slug", collection ? collection->slug : "", error) ||
      !philatelist_orm_bind_string(params, "title", collection ? collection->title : "", error) ||
      !philatelist_orm_bind_string(params, "description", collection ? collection->description : "", error) ||
      !philatelist_orm_bind_int(params, "is_public", collection && collection->is_public ? 1 : 0, error) ||
      !philatelist_orm_bind_string(params, "revision_action", revision_action ? revision_action : "update", error)) {
    g_object_unref(params); g_object_unref(stmt); return FALSE;
  }
  changed = philatelist_orm_statement_execute_non_select(orm, stmt, params, error);
  g_object_unref(params); g_object_unref(stmt);
  return philatelist_orm_non_select_succeeded(changed);
}

GPtrArray *philatelist_collection_repo_list_public(PhilatelistOrm *orm, GError **error)
{
  GdaDataModel *model; GPtrArray *list;
  g_return_val_if_fail(orm != NULL, NULL);
  model = philatelist_orm_execute_select(orm,
    "SELECT id, slug, title, description, is_public FROM collections WHERE is_public = 1 ORDER BY id ASC", error);
  if (model == NULL) return NULL;
  list = g_ptr_array_new_with_free_func((GDestroyNotify) philatelist_collection_free);
  for (gint r = 0; r < gda_data_model_get_n_rows(model); r++) {
    PhilatelistCollection *c = collection_from_model_row(model, r, error);
    if (c == NULL) { g_ptr_array_unref(list); g_object_unref(model); return NULL; }
    g_ptr_array_add(list, c);
  }
  g_object_unref(model); return list;
}

GPtrArray *philatelist_collection_repo_list_all(PhilatelistOrm *orm, GError **error)
{
  GdaDataModel *model; GPtrArray *list;
  g_return_val_if_fail(orm != NULL, NULL);
  model = philatelist_orm_execute_select(orm,
    "SELECT id, slug, title, description, is_public FROM collections ORDER BY id ASC", error);
  if (model == NULL) return NULL;
  list = g_ptr_array_new_with_free_func((GDestroyNotify) philatelist_collection_free);
  for (gint r = 0; r < gda_data_model_get_n_rows(model); r++) {
    PhilatelistCollection *c = collection_from_model_row(model, r, error);
    if (c == NULL) { g_ptr_array_unref(list); g_object_unref(model); return NULL; }
    g_ptr_array_add(list, c);
  }
  g_object_unref(model); return list;
}

gboolean philatelist_collection_repo_get_by_slug(PhilatelistOrm *orm, const gchar *slug,
                                                 gboolean require_public,
                                                 PhilatelistCollection **collection, GError **error)
{
  GdaStatement *stmt; GdaSet *params; GdaDataModel *model;
  g_return_val_if_fail(orm != NULL, FALSE); g_return_val_if_fail(collection != NULL, FALSE);
  *collection = NULL;
  const gchar *sql = require_public
    ? "SELECT id, slug, title, description, is_public FROM collections WHERE slug = ##slug::gchararray AND is_public = 1 LIMIT 1"
    : "SELECT id, slug, title, description, is_public FROM collections WHERE slug = ##slug::gchararray LIMIT 1";
  stmt = philatelist_orm_parse_statement(orm, sql, &params, error);
  if (stmt == NULL) return FALSE;
  if (!philatelist_orm_bind_string(params, "slug", slug, error)) {
    g_object_unref(params); g_object_unref(stmt); return FALSE;
  }
  model = philatelist_orm_statement_execute_select(orm, stmt, params, error);
  g_object_unref(params); g_object_unref(stmt);
  if (model && gda_data_model_get_n_rows(model) > 0) { *collection = collection_from_model_row(model, 0, error); g_object_unref(model); }
  else if (model) g_object_unref(model);
  return error == NULL || *error == NULL;
}

gboolean philatelist_collection_repo_get_by_id(PhilatelistOrm *orm, gint64 collection_id,
                                               PhilatelistCollection **collection, GError **error)
{
  GdaStatement *stmt; GdaSet *params; GdaDataModel *model;
  g_return_val_if_fail(orm != NULL, FALSE); g_return_val_if_fail(collection != NULL, FALSE);
  *collection = NULL;
  stmt = philatelist_orm_parse_statement(orm,
    "SELECT id, slug, title, description, is_public FROM collections WHERE id = ##id::gint64 LIMIT 1",
    &params, error);
  if (stmt == NULL) return FALSE;
  if (!philatelist_orm_bind_int64(params, "id", collection_id, error)) {
    g_object_unref(params); g_object_unref(stmt); return FALSE;
  }
  model = philatelist_orm_statement_execute_select(orm, stmt, params, error);
  g_object_unref(params); g_object_unref(stmt);
  if (model && gda_data_model_get_n_rows(model) > 0) { *collection = collection_from_model_row(model, 0, error); g_object_unref(model); }
  else if (model) g_object_unref(model);
  return error == NULL || *error == NULL;
}

GPtrArray *philatelist_collection_repo_revision_list(PhilatelistOrm *orm, const gchar *slug, GError **error)
{
  GdaStatement *stmt; GdaSet *params; GdaDataModel *model; GPtrArray *revs;
  g_return_val_if_fail(orm != NULL, NULL);
  stmt = philatelist_orm_parse_statement(orm,
    "SELECT r.id, r.collection_id, r.slug, r.title, r.description, r.is_public, r.revision_action, r.recorded_at "
    "FROM collection_revisions r JOIN collections c ON c.id = r.collection_id "
    "WHERE c.slug = ##slug::gchararray ORDER BY r.id DESC", &params, error);
  if (stmt == NULL) return NULL;
  if (!philatelist_orm_bind_string(params, "slug", slug, error)) {
    g_object_unref(params); g_object_unref(stmt); return NULL;
  }
  model = philatelist_orm_statement_execute_select(orm, stmt, params, error);
  g_object_unref(params); g_object_unref(stmt);
  if (model == NULL) return NULL;
  revs = g_ptr_array_new_with_free_func((GDestroyNotify) philatelist_collection_revision_free);
  for (gint r = 0; r < gda_data_model_get_n_rows(model); r++) {
    PhilatelistCollectionRevision *rev = revision_from_model_row(model, r, error);
    if (rev == NULL) { g_ptr_array_unref(revs); g_object_unref(model); return NULL; }
    g_ptr_array_add(revs, rev);
  }
  g_object_unref(model); return revs;
}

gboolean philatelist_collection_repo_get_revision_by_id(PhilatelistOrm *orm, gint64 revision_id,
                                                        PhilatelistCollectionRevision **revision, GError **error)
{
  GdaStatement *stmt; GdaSet *params; GdaDataModel *model;
  g_return_val_if_fail(orm != NULL, FALSE); g_return_val_if_fail(revision != NULL, FALSE);
  *revision = NULL;
  stmt = philatelist_orm_parse_statement(orm,
    "SELECT id, collection_id, slug, title, description, is_public, revision_action, recorded_at "
    "FROM collection_revisions WHERE id = ##id::gint64 LIMIT 1", &params, error);
  if (stmt == NULL) return FALSE;
  if (!philatelist_orm_bind_int64(params, "id", revision_id, error)) {
    g_object_unref(params); g_object_unref(stmt); return FALSE;
  }
  model = philatelist_orm_statement_execute_select(orm, stmt, params, error);
  g_object_unref(params); g_object_unref(stmt);
  if (model && gda_data_model_get_n_rows(model) > 0) { *revision = revision_from_model_row(model, 0, error); g_object_unref(model); }
  else if (model) g_object_unref(model);
  return error == NULL || *error == NULL;
}
