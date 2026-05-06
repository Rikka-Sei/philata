#include "philatelist/search.h"

#include "philatelist/input.h"
#include "philatelist/orm.h"
#include "search_repo.h"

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
                          const gchar *query, PhilatelistSearchResults **results, GError **error)
{
  NormalizedSearchInput normalized;
  PhilatelistOrm *orm = NULL;
  PhilatelistSearchResults *sr = NULL;
  GPtrArray *part = NULL;

  g_return_val_if_fail(results != NULL, FALSE);
  *results = NULL;
  if (!normalize_query(query, &normalized, error)) return FALSE;

  orm = philatelist_orm_open(config, error);
  if (orm == NULL) { normalized_search_input_clear(&normalized); return FALSE; }

  sr = g_new0(PhilatelistSearchResults, 1);
  sr->query = g_strdup(normalized.query);
  sr->collections = g_ptr_array_new_with_free_func((GDestroyNotify) philatelist_collection_free);
  sr->stamps = g_ptr_array_new_with_free_func((GDestroyNotify) philatelist_stamp_free);

  part = philatelist_search_repo_find_public_collections(orm, normalized.like_pattern, error);
  if (part != NULL) { merge_unique_collections(sr->collections, part); }

  part = philatelist_search_repo_find_public_stamps(orm, normalized.like_pattern, error);
  if (part != NULL) { merge_unique_stamps(sr->stamps, part); }

  part = philatelist_search_repo_find_public_stamps_by_tag(orm, normalized.like_pattern, error);
  if (part != NULL) { merge_unique_stamps(sr->stamps, part); }

  philatelist_orm_close(orm);
  normalized_search_input_clear(&normalized);
  *results = sr;
  return TRUE;
}
