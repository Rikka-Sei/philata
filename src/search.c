#include "philatelist/search.h"

#include "db_internal.h"
#include "philatelist/input.h"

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

static PhilatelistCollection *
search_collection_new(gint64 id,
                      const gchar *slug,
                      const gchar *title,
                      const gchar *description,
                      gboolean is_public)
{
  PhilatelistCollection *collection = g_new0(PhilatelistCollection, 1);

  collection->id = id;
  collection->slug = g_strdup(slug != NULL ? slug : "");
  collection->title = g_strdup(title != NULL ? title : "");
  collection->description = g_strdup(description != NULL ? description : "");
  collection->is_public = is_public;
  return collection;
}

static PhilatelistStamp *
search_stamp_new(gint64 id,
                 gint64 collection_id,
                 const gchar *title,
                 const gchar *description,
                 const gchar *image_path)
{
  PhilatelistStamp *stamp = g_new0(PhilatelistStamp, 1);

  stamp->id = id;
  stamp->collection_id = collection_id;
  stamp->title = g_strdup(title != NULL ? title : "");
  stamp->description = g_strdup(description != NULL ? description : "");
  stamp->image_path = g_strdup(image_path != NULL ? image_path : "");
  return stamp;
}

static gboolean
sqlite_search_collections(PhilatelistDb *db,
                          const gchar *like_pattern,
                          GPtrArray *collections,
                          GError **error)
{
  sqlite3_stmt *stmt = NULL;
  int rc = SQLITE_ERROR;

  rc = sqlite3_prepare_v2(db->handle.sqlite,
                          "SELECT id, slug, title, description, is_public "
                          "FROM collections "
                          "WHERE is_public = 1 AND (title LIKE ? OR description LIKE ?) "
                          "ORDER BY id ASC",
                          -1,
                          &stmt,
                          NULL);
  if (rc != SQLITE_OK) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to prepare sqlite collection search");
    return FALSE;
  }

  sqlite3_bind_text(stmt, 1, like_pattern, -1, SQLITE_TRANSIENT);
  sqlite3_bind_text(stmt, 2, like_pattern, -1, SQLITE_TRANSIENT);
  while ((rc = sqlite3_step(stmt)) == SQLITE_ROW) {
    g_ptr_array_add(collections,
                    search_collection_new(sqlite3_column_int64(stmt, 0),
                                          (const gchar *) sqlite3_column_text(stmt, 1),
                                          (const gchar *) sqlite3_column_text(stmt, 2),
                                          (const gchar *) sqlite3_column_text(stmt, 3),
                                          sqlite3_column_int(stmt, 4) != 0));
  }

  if (rc != SQLITE_DONE) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to fetch sqlite collection search results");
    sqlite3_finalize(stmt);
    return FALSE;
  }

  sqlite3_finalize(stmt);
  return TRUE;
}

static gboolean
sqlite_search_stamps(PhilatelistDb *db,
                     const gchar *like_pattern,
                     GPtrArray *stamps,
                     GError **error)
{
  sqlite3_stmt *stmt = NULL;
  int rc = SQLITE_ERROR;

  rc = sqlite3_prepare_v2(db->handle.sqlite,
                          "SELECT stamps.id, stamps.collection_id, stamps.title, stamps.description, stamps.image_path "
                          "FROM stamps "
                          "JOIN collections ON collections.id = stamps.collection_id "
                          "WHERE collections.is_public = 1 AND ("
                          "stamps.title LIKE ? OR "
                          "stamps.description LIKE ? OR "
                          "EXISTS ("
                          "  SELECT 1 FROM stamp_tags "
                          "  JOIN tags ON tags.id = stamp_tags.tag_id "
                          "  WHERE stamp_tags.stamp_id = stamps.id "
                          "    AND (tags.category LIKE ? OR tags.value LIKE ?)"
                          ")) "
                          "ORDER BY stamps.id ASC",
                          -1,
                          &stmt,
                          NULL);
  if (rc != SQLITE_OK) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to prepare sqlite stamp search");
    return FALSE;
  }

  sqlite3_bind_text(stmt, 1, like_pattern, -1, SQLITE_TRANSIENT);
  sqlite3_bind_text(stmt, 2, like_pattern, -1, SQLITE_TRANSIENT);
  sqlite3_bind_text(stmt, 3, like_pattern, -1, SQLITE_TRANSIENT);
  sqlite3_bind_text(stmt, 4, like_pattern, -1, SQLITE_TRANSIENT);
  while ((rc = sqlite3_step(stmt)) == SQLITE_ROW) {
    g_ptr_array_add(stamps,
                    search_stamp_new(sqlite3_column_int64(stmt, 0),
                                     sqlite3_column_int64(stmt, 1),
                                     (const gchar *) sqlite3_column_text(stmt, 2),
                                     (const gchar *) sqlite3_column_text(stmt, 3),
                                     (const gchar *) sqlite3_column_text(stmt, 4)));
  }

  if (rc != SQLITE_DONE) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to fetch sqlite stamp search results");
    sqlite3_finalize(stmt);
    return FALSE;
  }

  sqlite3_finalize(stmt);
  return TRUE;
}

static gboolean
mariadb_search_collections(PhilatelistDb *db,
                           const gchar *like_pattern,
                           GPtrArray *collections,
                           GError **error)
{
  MYSQL_STMT *stmt = mysql_stmt_init(db->handle.mariadb);
  MYSQL_BIND params[2];
  MYSQL_BIND result[5];
  unsigned long pattern_length = (unsigned long) strlen(like_pattern);
  my_ulonglong id = 0;
  gchar slug[256];
  gchar title[256];
  gchar description[4097];
  signed char is_public = 0;
  unsigned long slug_length = 0;
  unsigned long title_length = 0;
  unsigned long description_length = 0;
  int fetch_rc = 0;

  if (stmt == NULL) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to initialize mariadb collection search");
    return FALSE;
  }

  memset(params, 0, sizeof(params));
  memset(result, 0, sizeof(result));
  memset(slug, 0, sizeof(slug));
  memset(title, 0, sizeof(title));
  memset(description, 0, sizeof(description));

  if (mysql_stmt_prepare(stmt,
                         "SELECT id, slug, title, description, is_public "
                         "FROM collections "
                         "WHERE is_public = 1 AND (title LIKE ? OR description LIKE ?) "
                         "ORDER BY id ASC",
                         (unsigned long) strlen("SELECT id, slug, title, description, is_public "
                                                "FROM collections "
                                                "WHERE is_public = 1 AND (title LIKE ? OR description LIKE ?) "
                                                "ORDER BY id ASC")) != 0) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to prepare mariadb collection search: %s",
                mysql_stmt_error(stmt));
    mysql_stmt_close(stmt);
    return FALSE;
  }

  params[0].buffer_type = MYSQL_TYPE_STRING;
  params[0].buffer = (char *) like_pattern;
  params[0].buffer_length = pattern_length;
  params[0].length = &pattern_length;
  params[1].buffer_type = MYSQL_TYPE_STRING;
  params[1].buffer = (char *) like_pattern;
  params[1].buffer_length = pattern_length;
  params[1].length = &pattern_length;
  if (mysql_stmt_bind_param(stmt, params) != 0 || mysql_stmt_execute(stmt) != 0) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to execute mariadb collection search: %s",
                mysql_stmt_error(stmt));
    mysql_stmt_close(stmt);
    return FALSE;
  }

  result[0].buffer_type = MYSQL_TYPE_LONGLONG;
  result[0].buffer = &id;
  result[0].is_unsigned = 1;
  result[1].buffer_type = MYSQL_TYPE_STRING;
  result[1].buffer = slug;
  result[1].buffer_length = sizeof(slug);
  result[1].length = &slug_length;
  result[2].buffer_type = MYSQL_TYPE_STRING;
  result[2].buffer = title;
  result[2].buffer_length = sizeof(title);
  result[2].length = &title_length;
  result[3].buffer_type = MYSQL_TYPE_STRING;
  result[3].buffer = description;
  result[3].buffer_length = sizeof(description);
  result[3].length = &description_length;
  result[4].buffer_type = MYSQL_TYPE_TINY;
  result[4].buffer = &is_public;

  if (mysql_stmt_bind_result(stmt, result) != 0) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to bind mariadb collection search result: %s",
                mysql_stmt_error(stmt));
    mysql_stmt_close(stmt);
    return FALSE;
  }

  while ((fetch_rc = mysql_stmt_fetch(stmt)) == 0 || fetch_rc == MYSQL_DATA_TRUNCATED) {
    slug[MIN(slug_length, sizeof(slug) - 1)] = '\0';
    title[MIN(title_length, sizeof(title) - 1)] = '\0';
    description[MIN(description_length, sizeof(description) - 1)] = '\0';
    g_ptr_array_add(collections,
                    search_collection_new((gint64) id, slug, title, description, is_public != 0));
  }

  if (fetch_rc != MYSQL_NO_DATA) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to fetch mariadb collection search results: %s",
                mysql_stmt_error(stmt));
    mysql_stmt_close(stmt);
    return FALSE;
  }

  mysql_stmt_close(stmt);
  return TRUE;
}

static gboolean
mariadb_search_stamps(PhilatelistDb *db,
                      const gchar *like_pattern,
                      GPtrArray *stamps,
                      GError **error)
{
  MYSQL_STMT *stmt = mysql_stmt_init(db->handle.mariadb);
  MYSQL_BIND params[4];
  MYSQL_BIND result[5];
  unsigned long pattern_length = (unsigned long) strlen(like_pattern);
  my_ulonglong stamp_id = 0;
  my_ulonglong collection_id = 0;
  gchar title[256];
  gchar description[4097];
  gchar image_path[1025];
  unsigned long title_length = 0;
  unsigned long description_length = 0;
  unsigned long image_length = 0;
  int fetch_rc = 0;

  if (stmt == NULL) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to initialize mariadb stamp search");
    return FALSE;
  }

  memset(params, 0, sizeof(params));
  memset(result, 0, sizeof(result));
  memset(title, 0, sizeof(title));
  memset(description, 0, sizeof(description));
  memset(image_path, 0, sizeof(image_path));

  if (mysql_stmt_prepare(stmt,
                         "SELECT stamps.id, stamps.collection_id, stamps.title, stamps.description, stamps.image_path "
                         "FROM stamps "
                         "JOIN collections ON collections.id = stamps.collection_id "
                         "WHERE collections.is_public = 1 AND ("
                         "stamps.title LIKE ? OR "
                         "stamps.description LIKE ? OR "
                         "EXISTS ("
                         "  SELECT 1 FROM stamp_tags "
                         "  JOIN tags ON tags.id = stamp_tags.tag_id "
                         "  WHERE stamp_tags.stamp_id = stamps.id "
                         "    AND (tags.category LIKE ? OR tags.value LIKE ?)"
                         ")) "
                         "ORDER BY stamps.id ASC",
                         (unsigned long) strlen("SELECT stamps.id, stamps.collection_id, stamps.title, stamps.description, stamps.image_path "
                                                "FROM stamps "
                                                "JOIN collections ON collections.id = stamps.collection_id "
                                                "WHERE collections.is_public = 1 AND ("
                                                "stamps.title LIKE ? OR "
                                                "stamps.description LIKE ? OR "
                                                "EXISTS ("
                                                "  SELECT 1 FROM stamp_tags "
                                                "  JOIN tags ON tags.id = stamp_tags.tag_id "
                                                "  WHERE stamp_tags.stamp_id = stamps.id "
                                                "    AND (tags.category LIKE ? OR tags.value LIKE ?)"
                                                ")) "
                                                "ORDER BY stamps.id ASC")) != 0) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to prepare mariadb stamp search: %s",
                mysql_stmt_error(stmt));
    mysql_stmt_close(stmt);
    return FALSE;
  }

  for (guint i = 0; i < 4; i++) {
    params[i].buffer_type = MYSQL_TYPE_STRING;
    params[i].buffer = (char *) like_pattern;
    params[i].buffer_length = pattern_length;
    params[i].length = &pattern_length;
  }
  if (mysql_stmt_bind_param(stmt, params) != 0 || mysql_stmt_execute(stmt) != 0) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to execute mariadb stamp search: %s",
                mysql_stmt_error(stmt));
    mysql_stmt_close(stmt);
    return FALSE;
  }

  result[0].buffer_type = MYSQL_TYPE_LONGLONG;
  result[0].buffer = &stamp_id;
  result[0].is_unsigned = 1;
  result[1].buffer_type = MYSQL_TYPE_LONGLONG;
  result[1].buffer = &collection_id;
  result[1].is_unsigned = 1;
  result[2].buffer_type = MYSQL_TYPE_STRING;
  result[2].buffer = title;
  result[2].buffer_length = sizeof(title);
  result[2].length = &title_length;
  result[3].buffer_type = MYSQL_TYPE_STRING;
  result[3].buffer = description;
  result[3].buffer_length = sizeof(description);
  result[3].length = &description_length;
  result[4].buffer_type = MYSQL_TYPE_STRING;
  result[4].buffer = image_path;
  result[4].buffer_length = sizeof(image_path);
  result[4].length = &image_length;

  if (mysql_stmt_bind_result(stmt, result) != 0) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to bind mariadb stamp search result: %s",
                mysql_stmt_error(stmt));
    mysql_stmt_close(stmt);
    return FALSE;
  }

  while ((fetch_rc = mysql_stmt_fetch(stmt)) == 0 || fetch_rc == MYSQL_DATA_TRUNCATED) {
    title[MIN(title_length, sizeof(title) - 1)] = '\0';
    description[MIN(description_length, sizeof(description) - 1)] = '\0';
    image_path[MIN(image_length, sizeof(image_path) - 1)] = '\0';
    g_ptr_array_add(stamps,
                    search_stamp_new((gint64) stamp_id, (gint64) collection_id, title, description, image_path));
  }

  if (fetch_rc != MYSQL_NO_DATA) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to fetch mariadb stamp search results: %s",
                mysql_stmt_error(stmt));
    mysql_stmt_close(stmt);
    return FALSE;
  }

  mysql_stmt_close(stmt);
  return TRUE;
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
  PhilatelistDb *db = NULL;
  PhilatelistSearchResults *search_results = NULL;
  gboolean ok = FALSE;

  g_return_val_if_fail(results != NULL, FALSE);
  *results = NULL;

  if (!normalize_query(query, &normalized, error)) {
    return FALSE;
  }

  db = philatelist_db_open(config, error);
  if (db == NULL) {
    normalized_search_input_clear(&normalized);
    return FALSE;
  }

  search_results = g_new0(PhilatelistSearchResults, 1);
  search_results->query = g_strdup(normalized.query);
  search_results->collections = g_ptr_array_new_with_free_func((GDestroyNotify) philatelist_collection_free);
  search_results->stamps = g_ptr_array_new_with_free_func((GDestroyNotify) philatelist_stamp_free);

  if (db->backend == PHILATELIST_DB_BACKEND_SQLITE) {
    ok = sqlite_search_collections(db, normalized.like_pattern, search_results->collections, error) &&
         sqlite_search_stamps(db, normalized.like_pattern, search_results->stamps, error);
  } else {
    ok = mariadb_search_collections(db, normalized.like_pattern, search_results->collections, error) &&
         mariadb_search_stamps(db, normalized.like_pattern, search_results->stamps, error);
  }

  philatelist_db_close(db);
  normalized_search_input_clear(&normalized);

  if (!ok) {
    philatelist_search_results_free(search_results);
    return FALSE;
  }

  *results = search_results;
  return TRUE;
}
