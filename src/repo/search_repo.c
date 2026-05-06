#include "search_repo.h"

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

static PhilatelistStamp *
stamp_from_model_row(GdaDataModel *model, gint row, GError **error)
{
  PhilatelistStamp *s = g_new0(PhilatelistStamp, 1);
  s->id = philatelist_orm_model_get_int64(model, 0, row, error);
  s->collection_id = philatelist_orm_model_get_int64(model, 1, row, error);
  s->title = philatelist_orm_model_dup_string(model, 2, row, error);
  s->description = philatelist_orm_model_dup_string(model, 3, row, error);
  s->image_path = philatelist_orm_model_dup_string(model, 4, row, error);
  if (error != NULL && *error != NULL) { philatelist_stamp_free(s); return NULL; }
  return s;
}

static gboolean
execute_and_collect(PhilatelistOrm *orm, const gchar *sql, const gchar *pattern,
                    GPtrArray *results, gboolean is_collection, GError **error)
{
  GdaStatement *stmt = NULL;
  GdaSet *params = NULL;
  GdaDataModel *model = NULL;

  stmt = philatelist_orm_parse_statement(orm, sql, &params, error);
  if (stmt == NULL) return FALSE;

  if (!philatelist_orm_bind_string(params, "pattern", pattern, error)) {
    g_object_unref(params); g_object_unref(stmt); return FALSE;
  }

  model = philatelist_orm_statement_execute_select(orm, stmt, params, error);
  g_object_unref(params); g_object_unref(stmt);
  if (model == NULL) return FALSE;

  for (gint r = 0; r < gda_data_model_get_n_rows(model); r++) {
    if (is_collection) {
      PhilatelistCollection *c = collection_from_model_row(model, r, error);
      if (c == NULL) { g_object_unref(model); return FALSE; }
      g_ptr_array_add(results, c);
    } else {
      PhilatelistStamp *s = stamp_from_model_row(model, r, error);
      if (s == NULL) { g_object_unref(model); return FALSE; }
      g_ptr_array_add(results, s);
    }
  }
  g_object_unref(model);
  return TRUE;
}

GPtrArray *
philatelist_search_repo_find_public_collections(PhilatelistOrm *orm,
                                                const gchar *like_pattern, GError **error)
{
  GPtrArray *results;
  const gchar *sql =
    "SELECT id, slug, title, description, is_public FROM collections "
    "WHERE is_public = 1 AND (title LIKE ##pattern::gchararray OR description LIKE ##pattern::gchararray) ORDER BY id ASC";

  g_return_val_if_fail(orm != NULL, NULL);
  results = g_ptr_array_new_with_free_func((GDestroyNotify) philatelist_collection_free);
  if (!execute_and_collect(orm, sql, like_pattern, results, TRUE, error)) {
    g_ptr_array_unref(results);
    if (error == NULL || *error == NULL) return NULL;
    return NULL;
  }
  return results;
}

GPtrArray *
philatelist_search_repo_find_public_stamps(PhilatelistOrm *orm,
                                           const gchar *like_pattern, GError **error)
{
  GPtrArray *results;
  const gchar *sql =
    "SELECT stamps.id, stamps.collection_id, stamps.title, stamps.description, stamps.image_path "
    "FROM stamps JOIN collections ON collections.id = stamps.collection_id "
    "WHERE collections.is_public = 1 "
    "AND (stamps.title LIKE ##pattern::gchararray OR stamps.description LIKE ##pattern::gchararray) "
    "ORDER BY stamps.id ASC";

  g_return_val_if_fail(orm != NULL, NULL);
  results = g_ptr_array_new_with_free_func((GDestroyNotify) philatelist_stamp_free);
  if (!execute_and_collect(orm, sql, like_pattern, results, FALSE, error)) {
    g_ptr_array_unref(results);
    if (error == NULL || *error == NULL) return NULL;
    return NULL;
  }
  return results;
}

GPtrArray *
philatelist_search_repo_find_public_stamps_by_tag(PhilatelistOrm *orm,
                                                  const gchar *like_pattern, GError **error)
{
  GPtrArray *results;
  const gchar *sql =
    "SELECT stamps.id, stamps.collection_id, stamps.title, stamps.description, stamps.image_path "
    "FROM stamps "
    "JOIN collections ON collections.id = stamps.collection_id "
    "JOIN stamp_tags ON stamp_tags.stamp_id = stamps.id "
    "JOIN tags ON tags.id = stamp_tags.tag_id "
    "WHERE collections.is_public = 1 "
    "AND (tags.category LIKE ##pattern::gchararray OR tags.value LIKE ##pattern::gchararray) "
    "ORDER BY stamps.id ASC";

  g_return_val_if_fail(orm != NULL, NULL);
  results = g_ptr_array_new_with_free_func((GDestroyNotify) philatelist_stamp_free);
  if (!execute_and_collect(orm, sql, like_pattern, results, FALSE, error)) {
    g_ptr_array_unref(results);
    if (error == NULL || *error == NULL) return NULL;
    return NULL;
  }
  return results;
}
