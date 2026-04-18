#include "philatelist/search.h"

#include "philatelist/input.h"
#include "philatelist/orm.h"

typedef struct {
  gchar *query;
  gchar *like_pattern;
} NormalizedSearchInput;

static void
normalized_search_input_clear(NormalizedSearchInput *input)
{
  if (input == NULL) {
    return;
  }

  g_free(input->query);
  g_free(input->like_pattern);
}

static gboolean
normalize_query(const gchar *query,
                NormalizedSearchInput *normalized,
                GError **error)
{
  GError *local_error = NULL;

  memset(normalized, 0, sizeof(*normalized));

  if (!philatelist_input_normalize(query, 128, &normalized->query, &local_error)) {
    g_set_error(error,
                PHILATELIST_SEARCH_ERROR,
                PHILATELIST_SEARCH_ERROR_INVALID_QUERY,
                "%s",
                local_error != NULL ? local_error->message : "invalid query");
    g_clear_error(&local_error);
    return FALSE;
  }

  normalized->like_pattern = g_strdup_printf("%%%s%%", normalized->query);
  return TRUE;
}

static gchar *
escape_sql_string(const gchar *input)
{
  GString *out = g_string_new(NULL);

  for (const gchar *cursor = input; *cursor != '\0'; cursor++) {
    if (*cursor == '\'') {
      g_string_append(out, "''");
    } else {
      g_string_append_c(out, *cursor);
    }
  }

  return g_string_free(out, FALSE);
}

static PhilatelistCollection *
collection_from_model_row(GdaDataModel *model,
                          gint row,
                          GError **error)
{
  const GValue *id_value = NULL;
  const GValue *slug_value = NULL;
  const GValue *title_value = NULL;
  const GValue *description_value = NULL;
  const GValue *public_value = NULL;
  PhilatelistCollection *collection = NULL;

  id_value = gda_data_model_get_value_at(model, 0, row, error);
  slug_value = gda_data_model_get_value_at(model, 1, row, error);
  title_value = gda_data_model_get_value_at(model, 2, row, error);
  description_value = gda_data_model_get_value_at(model, 3, row, error);
  public_value = gda_data_model_get_value_at(model, 4, row, error);
  if (id_value == NULL || slug_value == NULL || title_value == NULL ||
      description_value == NULL || public_value == NULL) {
    return NULL;
  }

  collection = g_new0(PhilatelistCollection, 1);
  collection->id = philatelist_orm_value_as_int64(id_value);
  collection->slug = philatelist_orm_value_dup_string(slug_value);
  collection->title = philatelist_orm_value_dup_string(title_value);
  collection->description = philatelist_orm_value_dup_string(description_value);
  collection->is_public = philatelist_orm_value_as_int64(public_value) != 0;
  return collection;
}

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
collection_results_from_model(GdaDataModel *model,
                              GError **error)
{
  GPtrArray *collections = g_ptr_array_new_with_free_func((GDestroyNotify) philatelist_collection_free);

  for (gint row = 0; row < gda_data_model_get_n_rows(model); row++) {
    PhilatelistCollection *collection = collection_from_model_row(model, row, error);
    if (collection == NULL) {
      g_ptr_array_unref(collections);
      return NULL;
    }
    g_ptr_array_add(collections, collection);
  }

  return collections;
}

static GPtrArray *
stamp_results_from_model(GdaDataModel *model,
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

static void
merge_unique_collections(GPtrArray *target,
                         GPtrArray *source)
{
  for (guint i = 0; i < source->len; i++) {
    PhilatelistCollection *candidate = g_ptr_array_steal_index(source, i);
    gboolean exists = FALSE;
    i--;

    for (guint j = 0; j < target->len; j++) {
      PhilatelistCollection *current = g_ptr_array_index(target, j);
      if (current->id == candidate->id) {
        exists = TRUE;
        break;
      }
    }

    if (!exists) {
      g_ptr_array_add(target, candidate);
    } else {
      philatelist_collection_free(candidate);
    }
  }

  g_ptr_array_unref(source);
}

static void
merge_unique_stamps(GPtrArray *target,
                    GPtrArray *source)
{
  for (guint i = 0; i < source->len; i++) {
    PhilatelistStamp *candidate = g_ptr_array_steal_index(source, i);
    gboolean exists = FALSE;
    i--;

    for (guint j = 0; j < target->len; j++) {
      PhilatelistStamp *current = g_ptr_array_index(target, j);
      if (current->id == candidate->id) {
        exists = TRUE;
        break;
      }
    }

    if (!exists) {
      g_ptr_array_add(target, candidate);
    } else {
      philatelist_stamp_free(candidate);
    }
  }

  g_ptr_array_unref(source);
}

GQuark
philatelist_search_error_quark(void)
{
  return g_quark_from_static_string("philatelist-search-error");
}

void
philatelist_search_results_free(PhilatelistSearchResults *results)
{
  if (results == NULL) {
    return;
  }

  g_free(results->query);
  g_clear_pointer(&results->collections, g_ptr_array_unref);
  g_clear_pointer(&results->stamps, g_ptr_array_unref);
  g_free(results);
}

gboolean
philatelist_search_public(const PhilatelistConfig *config,
                          const gchar *query,
                          PhilatelistSearchResults **results,
                          GError **error)
{
  NormalizedSearchInput normalized;
  PhilatelistOrm *orm = NULL;
  PhilatelistSearchResults *search_results = NULL;
  GdaStatement *collection_stmt = NULL;
  GdaStatement *stamp_stmt = NULL;
  GdaStatement *tag_stamp_stmt = NULL;
  GdaSet *collection_params = NULL;
  GdaSet *stamp_params = NULL;
  GdaSet *tag_stamp_params = NULL;
  GdaDataModel *collection_model = NULL;
  GdaDataModel *stamp_model = NULL;
  GdaDataModel *tag_stamp_model = NULL;
  gboolean ok = FALSE;

  g_return_val_if_fail(results != NULL, FALSE);
  *results = NULL;

  if (!normalize_query(query, &normalized, error)) {
    return FALSE;
  }

  orm = philatelist_orm_open(config, error);
  if (orm == NULL) {
    normalized_search_input_clear(&normalized);
    return FALSE;
  }

  search_results = g_new0(PhilatelistSearchResults, 1);
  search_results->query = g_strdup(normalized.query);
  search_results->collections = g_ptr_array_new_with_free_func((GDestroyNotify) philatelist_collection_free);
  search_results->stamps = g_ptr_array_new_with_free_func((GDestroyNotify) philatelist_stamp_free);

  {
    gchar *escaped_pattern = escape_sql_string(normalized.like_pattern);
    gchar *collection_title_sql = g_strdup_printf(
      "SELECT id, slug, title, description, is_public "
      "FROM collections WHERE is_public = 1 AND title LIKE '%s' ORDER BY id ASC",
      escaped_pattern);
    gchar *collection_description_sql = g_strdup_printf(
      "SELECT id, slug, title, description, is_public "
      "FROM collections WHERE is_public = 1 AND description LIKE '%s' ORDER BY id ASC",
      escaped_pattern);
    gchar *stamp_title_sql = g_strdup_printf(
      "SELECT stamps.id, stamps.collection_id, stamps.title, stamps.description, stamps.image_path "
      "FROM stamps JOIN collections ON collections.id = stamps.collection_id "
      "WHERE collections.is_public = 1 AND stamps.title LIKE '%s' ORDER BY stamps.id ASC",
      escaped_pattern);
    gchar *stamp_description_sql = g_strdup_printf(
      "SELECT stamps.id, stamps.collection_id, stamps.title, stamps.description, stamps.image_path "
      "FROM stamps JOIN collections ON collections.id = stamps.collection_id "
      "WHERE collections.is_public = 1 AND stamps.description LIKE '%s' ORDER BY stamps.id ASC",
      escaped_pattern);
    gchar *stamp_tag_sql = g_strdup_printf(
      "SELECT stamps.id, stamps.collection_id, stamps.title, stamps.description, stamps.image_path "
      "FROM stamps "
      "JOIN collections ON collections.id = stamps.collection_id "
      "JOIN stamp_tags ON stamp_tags.stamp_id = stamps.id "
      "JOIN tags ON tags.id = stamp_tags.tag_id "
      "WHERE collections.is_public = 1 "
      "AND (tags.category LIKE '%s' OR tags.value LIKE '%s') "
      "ORDER BY stamps.id ASC",
      escaped_pattern,
      escaped_pattern);

    collection_model = philatelist_orm_execute_select(orm, collection_title_sql, error);
    if (collection_model == NULL && error != NULL && *error != NULL) {
      g_printerr("collection-title search failed: %s\n", (*error)->message);
    }
    if (collection_model != NULL) {
      gchar *dump = gda_data_model_dump_as_string(collection_model);
      g_printerr("collection-title model:\n%s\n", dump);
      g_free(dump);
      GPtrArray *collections = collection_results_from_model(collection_model, error);
      if (collections != NULL) {
        merge_unique_collections(search_results->collections, collections);
      }
      g_object_unref(collection_model);
      collection_model = NULL;
    }

    if (error == NULL || *error == NULL) {
      collection_model = philatelist_orm_execute_select(orm, collection_description_sql, error);
      if (collection_model == NULL && error != NULL && *error != NULL) {
        g_printerr("collection-description search failed: %s\n", (*error)->message);
      }
      if (collection_model != NULL) {
        GPtrArray *collections = collection_results_from_model(collection_model, error);
        if (collections != NULL) {
          merge_unique_collections(search_results->collections, collections);
        }
        g_object_unref(collection_model);
        collection_model = NULL;
      }
    }

    if (error == NULL || *error == NULL) {
      stamp_model = philatelist_orm_execute_select(orm, stamp_title_sql, error);
      if (stamp_model == NULL && error != NULL && *error != NULL) {
        g_printerr("stamp-title search failed: %s\n", (*error)->message);
      }
      if (stamp_model != NULL) {
        GPtrArray *stamps = stamp_results_from_model(stamp_model, error);
        if (stamps != NULL) {
          merge_unique_stamps(search_results->stamps, stamps);
        }
        g_object_unref(stamp_model);
        stamp_model = NULL;
      }
    }

    if (error == NULL || *error == NULL) {
      stamp_model = philatelist_orm_execute_select(orm, stamp_description_sql, error);
      if (stamp_model == NULL && error != NULL && *error != NULL) {
        g_printerr("stamp-description search failed: %s\n", (*error)->message);
      }
      if (stamp_model != NULL) {
        GPtrArray *stamps = stamp_results_from_model(stamp_model, error);
        if (stamps != NULL) {
          merge_unique_stamps(search_results->stamps, stamps);
        }
        g_object_unref(stamp_model);
        stamp_model = NULL;
      }
    }

    if (error == NULL || *error == NULL) {
      tag_stamp_model = philatelist_orm_execute_select(orm, stamp_tag_sql, error);
      if (tag_stamp_model == NULL && error != NULL && *error != NULL) {
        g_printerr("stamp-tag search failed: %s\n", (*error)->message);
      }
      if (tag_stamp_model != NULL) {
        GPtrArray *stamps = stamp_results_from_model(tag_stamp_model, error);
        if (stamps != NULL) {
          merge_unique_stamps(search_results->stamps, stamps);
        }
        g_object_unref(tag_stamp_model);
        tag_stamp_model = NULL;
      }
    }

    g_free(escaped_pattern);
    g_free(collection_title_sql);
    g_free(collection_description_sql);
    g_free(stamp_title_sql);
    g_free(stamp_description_sql);
    g_free(stamp_tag_sql);
  }

  ok = (error == NULL || *error == NULL);
  philatelist_orm_close(orm);
  normalized_search_input_clear(&normalized);

  if (!ok) {
    if (error != NULL && *error != NULL) {
      g_printerr("search failed: %s\n", (*error)->message);
    }
    philatelist_search_results_free(search_results);
    return FALSE;
  }

  *results = search_results;
  return TRUE;
}
