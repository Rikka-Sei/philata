#include "philatelist/collection.h"

#include "db_internal.h"
#include "philatelist/input.h"

typedef struct {
  gchar *slug;
  gchar *title;
  gchar *description;
} NormalizedCollectionInput;

static void
normalized_collection_input_clear(NormalizedCollectionInput *input)
{
  if (input == NULL) {
    return;
  }

  g_free(input->slug);
  g_free(input->title);
  g_free(input->description);
}

static gboolean
slug_is_valid(const gchar *slug)
{
  if (slug == NULL || slug[0] == '\0') {
    return FALSE;
  }

  for (const gchar *cursor = slug; *cursor != '\0'; cursor++) {
    if (!(g_ascii_islower(*cursor) || g_ascii_isdigit(*cursor) || *cursor == '-')) {
      return FALSE;
    }
  }

  return TRUE;
}

static gboolean
normalize_description(const gchar *raw_description,
                      gchar **normalized_description,
                      GError **error)
{
  gchar *description = NULL;

  if (raw_description == NULL) {
    *normalized_description = g_strdup("");
    return TRUE;
  }

  if (!g_utf8_validate(raw_description, -1, NULL)) {
    g_set_error(error,
                PHILATELIST_COLLECTION_ERROR,
                PHILATELIST_COLLECTION_ERROR_INVALID_DESCRIPTION,
                "description must be valid UTF-8");
    return FALSE;
  }

  description = g_strstrip(g_strdup(raw_description));
  if (strlen(description) > 4096) {
    g_set_error(error,
                PHILATELIST_COLLECTION_ERROR,
                PHILATELIST_COLLECTION_ERROR_INVALID_DESCRIPTION,
                "description is too long");
    g_free(description);
    return FALSE;
  }

  *normalized_description = description;
  return TRUE;
}

static gboolean
normalize_collection_input(const gchar *slug,
                           const gchar *title,
                           const gchar *description,
                           NormalizedCollectionInput *normalized,
                           GError **error)
{
  GError *local_error = NULL;

  memset(normalized, 0, sizeof(*normalized));

  if (!philatelist_input_normalize(slug, 128, &normalized->slug, &local_error)) {
    g_set_error(error,
                PHILATELIST_COLLECTION_ERROR,
                PHILATELIST_COLLECTION_ERROR_INVALID_SLUG,
                "%s",
                local_error != NULL ? local_error->message : "invalid slug");
    g_clear_error(&local_error);
    return FALSE;
  }

  if (!slug_is_valid(normalized->slug)) {
    g_set_error(error,
                PHILATELIST_COLLECTION_ERROR,
                PHILATELIST_COLLECTION_ERROR_INVALID_SLUG,
                "slug must only contain lowercase letters, digits, and hyphens");
    normalized_collection_input_clear(normalized);
    return FALSE;
  }

  if (!philatelist_input_normalize(title, 255, &normalized->title, &local_error)) {
    g_set_error(error,
                PHILATELIST_COLLECTION_ERROR,
                PHILATELIST_COLLECTION_ERROR_INVALID_TITLE,
                "%s",
                local_error != NULL ? local_error->message : "invalid title");
    g_clear_error(&local_error);
    normalized_collection_input_clear(normalized);
    return FALSE;
  }

  if (!normalize_description(description, &normalized->description, error)) {
    normalized_collection_input_clear(normalized);
    return FALSE;
  }

  return TRUE;
}

static PhilatelistCollection *
collection_new(gint64 id,
               const gchar *slug,
               const gchar *title,
               const gchar *description,
               gboolean is_public)
{
  PhilatelistCollection *collection = g_new0(PhilatelistCollection, 1);

  collection->id = id;
  collection->slug = g_strdup(slug);
  collection->title = g_strdup(title);
  collection->description = g_strdup(description != NULL ? description : "");
  collection->is_public = is_public;
  return collection;
}

static gboolean
sqlite_create_collection(PhilatelistDb *db,
                         const NormalizedCollectionInput *input,
                         gboolean is_public,
                         gint64 *collection_id,
                         GError **error)
{
  sqlite3_stmt *stmt = NULL;
  int rc = SQLITE_ERROR;
  gboolean ok = FALSE;

  rc = sqlite3_prepare_v2(db->handle.sqlite,
                          "INSERT INTO collections(slug, title, description, is_public) VALUES (?, ?, ?, ?)",
                          -1,
                          &stmt,
                          NULL);
  if (rc != SQLITE_OK) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to prepare sqlite collection insert");
    return FALSE;
  }

  sqlite3_bind_text(stmt, 1, input->slug, -1, SQLITE_TRANSIENT);
  sqlite3_bind_text(stmt, 2, input->title, -1, SQLITE_TRANSIENT);
  sqlite3_bind_text(stmt, 3, input->description, -1, SQLITE_TRANSIENT);
  sqlite3_bind_int(stmt, 4, is_public ? 1 : 0);
  rc = sqlite3_step(stmt);

  if (rc == SQLITE_CONSTRAINT) {
    g_set_error(error,
                PHILATELIST_COLLECTION_ERROR,
                PHILATELIST_COLLECTION_ERROR_ALREADY_EXISTS,
                "collection slug already exists: %s",
                input->slug);
  } else if (rc != SQLITE_DONE) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to insert sqlite collection");
  } else {
    ok = TRUE;
    if (collection_id != NULL) {
      *collection_id = sqlite3_last_insert_rowid(db->handle.sqlite);
    }
  }

  sqlite3_finalize(stmt);
  return ok;
}

static GPtrArray *
sqlite_list_collections(PhilatelistDb *db,
                        gboolean public_only,
                        GError **error)
{
  sqlite3_stmt *stmt = NULL;
  GPtrArray *collections = g_ptr_array_new_with_free_func((GDestroyNotify) philatelist_collection_free);
  const gchar *sql = public_only
    ? "SELECT id, slug, title, description, is_public FROM collections WHERE is_public = 1 ORDER BY id ASC"
    : "SELECT id, slug, title, description, is_public FROM collections ORDER BY id ASC";
  int rc = SQLITE_ERROR;

  rc = sqlite3_prepare_v2(db->handle.sqlite, sql, -1, &stmt, NULL);
  if (rc != SQLITE_OK) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to prepare sqlite collection list");
    g_ptr_array_unref(collections);
    return NULL;
  }

  while ((rc = sqlite3_step(stmt)) == SQLITE_ROW) {
    g_ptr_array_add(collections,
                    collection_new(sqlite3_column_int64(stmt, 0),
                                   (const gchar *) sqlite3_column_text(stmt, 1),
                                   (const gchar *) sqlite3_column_text(stmt, 2),
                                   (const gchar *) sqlite3_column_text(stmt, 3),
                                   sqlite3_column_int(stmt, 4) != 0));
  }

  if (rc != SQLITE_DONE) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to fetch sqlite collection list");
    sqlite3_finalize(stmt);
    g_ptr_array_unref(collections);
    return NULL;
  }

  sqlite3_finalize(stmt);
  return collections;
}

static gboolean
sqlite_get_collection_by_slug(PhilatelistDb *db,
                              const gchar *slug,
                              gboolean public_only,
                              PhilatelistCollection **collection,
                              GError **error)
{
  sqlite3_stmt *stmt = NULL;
  const gchar *sql = public_only
    ? "SELECT id, slug, title, description, is_public FROM collections WHERE slug = ? AND is_public = 1 LIMIT 1"
    : "SELECT id, slug, title, description, is_public FROM collections WHERE slug = ? LIMIT 1";
  int rc = SQLITE_ERROR;

  *collection = NULL;

  rc = sqlite3_prepare_v2(db->handle.sqlite, sql, -1, &stmt, NULL);
  if (rc != SQLITE_OK) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to prepare sqlite collection lookup");
    return FALSE;
  }

  sqlite3_bind_text(stmt, 1, slug, -1, SQLITE_TRANSIENT);
  rc = sqlite3_step(stmt);
  if (rc == SQLITE_ROW) {
    *collection = collection_new(sqlite3_column_int64(stmt, 0),
                                 (const gchar *) sqlite3_column_text(stmt, 1),
                                 (const gchar *) sqlite3_column_text(stmt, 2),
                                 (const gchar *) sqlite3_column_text(stmt, 3),
                                 sqlite3_column_int(stmt, 4) != 0);
  } else if (rc != SQLITE_DONE) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to fetch sqlite collection");
    sqlite3_finalize(stmt);
    return FALSE;
  }

  sqlite3_finalize(stmt);
  return TRUE;
}

static gboolean
sqlite_get_collection_by_id(PhilatelistDb *db,
                            gint64 collection_id,
                            PhilatelistCollection **collection,
                            GError **error)
{
  sqlite3_stmt *stmt = NULL;
  int rc = SQLITE_ERROR;

  *collection = NULL;

  rc = sqlite3_prepare_v2(db->handle.sqlite,
                          "SELECT id, slug, title, description, is_public FROM collections WHERE id = ? LIMIT 1",
                          -1,
                          &stmt,
                          NULL);
  if (rc != SQLITE_OK) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to prepare sqlite collection id lookup");
    return FALSE;
  }

  sqlite3_bind_int64(stmt, 1, collection_id);
  rc = sqlite3_step(stmt);
  if (rc == SQLITE_ROW) {
    *collection = collection_new(sqlite3_column_int64(stmt, 0),
                                 (const gchar *) sqlite3_column_text(stmt, 1),
                                 (const gchar *) sqlite3_column_text(stmt, 2),
                                 (const gchar *) sqlite3_column_text(stmt, 3),
                                 sqlite3_column_int(stmt, 4) != 0);
  } else if (rc != SQLITE_DONE) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to fetch sqlite collection by id");
    sqlite3_finalize(stmt);
    return FALSE;
  }

  sqlite3_finalize(stmt);
  return TRUE;
}

static gboolean
mariadb_create_collection(PhilatelistDb *db,
                          const NormalizedCollectionInput *input,
                          gboolean is_public,
                          gint64 *collection_id,
                          GError **error)
{
  MYSQL_STMT *stmt = mysql_stmt_init(db->handle.mariadb);
  MYSQL_BIND params[4];
  unsigned long slug_length = (unsigned long) strlen(input->slug);
  unsigned long title_length = (unsigned long) strlen(input->title);
  unsigned long description_length = (unsigned long) strlen(input->description);
  signed char public_flag = is_public ? 1 : 0;
  gboolean ok = FALSE;

  if (stmt == NULL) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to initialize mariadb collection insert");
    return FALSE;
  }

  memset(params, 0, sizeof(params));
  if (mysql_stmt_prepare(stmt,
                         "INSERT INTO collections(slug, title, description, is_public) VALUES (?, ?, ?, ?)",
                         (unsigned long) strlen("INSERT INTO collections(slug, title, description, is_public) VALUES (?, ?, ?, ?)")) != 0) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to prepare mariadb collection insert: %s",
                mysql_stmt_error(stmt));
    mysql_stmt_close(stmt);
    return FALSE;
  }

  params[0].buffer_type = MYSQL_TYPE_STRING;
  params[0].buffer = (char *) input->slug;
  params[0].buffer_length = slug_length;
  params[0].length = &slug_length;
  params[1].buffer_type = MYSQL_TYPE_STRING;
  params[1].buffer = (char *) input->title;
  params[1].buffer_length = title_length;
  params[1].length = &title_length;
  params[2].buffer_type = MYSQL_TYPE_STRING;
  params[2].buffer = (char *) input->description;
  params[2].buffer_length = description_length;
  params[2].length = &description_length;
  params[3].buffer_type = MYSQL_TYPE_TINY;
  params[3].buffer = &public_flag;

  if (mysql_stmt_bind_param(stmt, params) != 0 || mysql_stmt_execute(stmt) != 0) {
    if (mysql_stmt_errno(stmt) == 1062) {
      g_set_error(error,
                  PHILATELIST_COLLECTION_ERROR,
                  PHILATELIST_COLLECTION_ERROR_ALREADY_EXISTS,
                  "collection slug already exists: %s",
                  input->slug);
    } else {
      g_set_error(error,
                  PHILATELIST_DB_ERROR,
                  PHILATELIST_DB_ERROR_QUERY_FAILED,
                  "failed to insert mariadb collection: %s",
                  mysql_stmt_error(stmt));
    }
  } else {
    ok = TRUE;
    if (collection_id != NULL) {
      *collection_id = (gint64) mysql_insert_id(db->handle.mariadb);
    }
  }

  mysql_stmt_close(stmt);
  return ok;
}

static GPtrArray *
mariadb_list_collections(PhilatelistDb *db,
                         gboolean public_only,
                         GError **error)
{
  MYSQL_STMT *stmt = mysql_stmt_init(db->handle.mariadb);
  MYSQL_BIND result[5];
  my_ulonglong id = 0;
  gchar slug[256];
  gchar title[256];
  gchar description[4097];
  signed char public_flag = 0;
  unsigned long slug_length = 0;
  unsigned long title_length = 0;
  unsigned long description_length = 0;
  int fetch_rc = 0;
  GPtrArray *collections = g_ptr_array_new_with_free_func((GDestroyNotify) philatelist_collection_free);
  const gchar *sql = public_only
    ? "SELECT id, slug, title, description, is_public FROM collections WHERE is_public = 1 ORDER BY id ASC"
    : "SELECT id, slug, title, description, is_public FROM collections ORDER BY id ASC";

  if (stmt == NULL) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to initialize mariadb collection list");
    g_ptr_array_unref(collections);
    return NULL;
  }

  memset(result, 0, sizeof(result));
  memset(slug, 0, sizeof(slug));
  memset(title, 0, sizeof(title));
  memset(description, 0, sizeof(description));

  if (mysql_stmt_prepare(stmt, sql, (unsigned long) strlen(sql)) != 0 ||
      mysql_stmt_execute(stmt) != 0) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to query mariadb collections: %s",
                mysql_stmt_error(stmt));
    mysql_stmt_close(stmt);
    g_ptr_array_unref(collections);
    return NULL;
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
  result[4].buffer = &public_flag;

  if (mysql_stmt_bind_result(stmt, result) != 0) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to bind mariadb collection list result: %s",
                mysql_stmt_error(stmt));
    mysql_stmt_close(stmt);
    g_ptr_array_unref(collections);
    return NULL;
  }

  while ((fetch_rc = mysql_stmt_fetch(stmt)) == 0 || fetch_rc == MYSQL_DATA_TRUNCATED) {
    slug[MIN(slug_length, sizeof(slug) - 1)] = '\0';
    title[MIN(title_length, sizeof(title) - 1)] = '\0';
    description[MIN(description_length, sizeof(description) - 1)] = '\0';
    g_ptr_array_add(collections,
                    collection_new((gint64) id, slug, title, description, public_flag != 0));
  }

  if (fetch_rc != MYSQL_NO_DATA) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to fetch mariadb collection list: %s",
                mysql_stmt_error(stmt));
    mysql_stmt_close(stmt);
    g_ptr_array_unref(collections);
    return NULL;
  }

  mysql_stmt_close(stmt);
  return collections;
}

static gboolean
mariadb_get_collection_by_slug(PhilatelistDb *db,
                               const gchar *slug,
                               gboolean public_only,
                               PhilatelistCollection **collection,
                               GError **error)
{
  MYSQL_STMT *stmt = mysql_stmt_init(db->handle.mariadb);
  MYSQL_BIND params[1];
  MYSQL_BIND result[5];
  unsigned long slug_param_length = (unsigned long) strlen(slug);
  my_ulonglong id = 0;
  gchar row_slug[256];
  gchar title[256];
  gchar description[4097];
  signed char public_flag = 0;
  unsigned long row_slug_length = 0;
  unsigned long title_length = 0;
  unsigned long description_length = 0;
  int fetch_rc = 0;
  const gchar *sql = public_only
    ? "SELECT id, slug, title, description, is_public FROM collections WHERE slug = ? AND is_public = 1 LIMIT 1"
    : "SELECT id, slug, title, description, is_public FROM collections WHERE slug = ? LIMIT 1";

  *collection = NULL;

  if (stmt == NULL) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to initialize mariadb collection lookup");
    return FALSE;
  }

  memset(params, 0, sizeof(params));
  memset(result, 0, sizeof(result));
  memset(row_slug, 0, sizeof(row_slug));
  memset(title, 0, sizeof(title));
  memset(description, 0, sizeof(description));

  if (mysql_stmt_prepare(stmt, sql, (unsigned long) strlen(sql)) != 0) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to prepare mariadb collection lookup: %s",
                mysql_stmt_error(stmt));
    mysql_stmt_close(stmt);
    return FALSE;
  }

  params[0].buffer_type = MYSQL_TYPE_STRING;
  params[0].buffer = (char *) slug;
  params[0].buffer_length = slug_param_length;
  params[0].length = &slug_param_length;
  if (mysql_stmt_bind_param(stmt, params) != 0 || mysql_stmt_execute(stmt) != 0) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to execute mariadb collection lookup: %s",
                mysql_stmt_error(stmt));
    mysql_stmt_close(stmt);
    return FALSE;
  }

  result[0].buffer_type = MYSQL_TYPE_LONGLONG;
  result[0].buffer = &id;
  result[0].is_unsigned = 1;
  result[1].buffer_type = MYSQL_TYPE_STRING;
  result[1].buffer = row_slug;
  result[1].buffer_length = sizeof(row_slug);
  result[1].length = &row_slug_length;
  result[2].buffer_type = MYSQL_TYPE_STRING;
  result[2].buffer = title;
  result[2].buffer_length = sizeof(title);
  result[2].length = &title_length;
  result[3].buffer_type = MYSQL_TYPE_STRING;
  result[3].buffer = description;
  result[3].buffer_length = sizeof(description);
  result[3].length = &description_length;
  result[4].buffer_type = MYSQL_TYPE_TINY;
  result[4].buffer = &public_flag;

  if (mysql_stmt_bind_result(stmt, result) != 0) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to bind mariadb collection lookup result: %s",
                mysql_stmt_error(stmt));
    mysql_stmt_close(stmt);
    return FALSE;
  }

  fetch_rc = mysql_stmt_fetch(stmt);
  if (fetch_rc == 0 || fetch_rc == MYSQL_DATA_TRUNCATED) {
    row_slug[MIN(row_slug_length, sizeof(row_slug) - 1)] = '\0';
    title[MIN(title_length, sizeof(title) - 1)] = '\0';
    description[MIN(description_length, sizeof(description) - 1)] = '\0';
    *collection = collection_new((gint64) id, row_slug, title, description, public_flag != 0);
  } else if (fetch_rc != MYSQL_NO_DATA) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to fetch mariadb collection lookup: %s",
                mysql_stmt_error(stmt));
    mysql_stmt_close(stmt);
    return FALSE;
  }

  mysql_stmt_close(stmt);
  return TRUE;
}

static gboolean
mariadb_get_collection_by_id(PhilatelistDb *db,
                             gint64 collection_id,
                             PhilatelistCollection **collection,
                             GError **error)
{
  MYSQL_STMT *stmt = mysql_stmt_init(db->handle.mariadb);
  MYSQL_BIND params[1];
  MYSQL_BIND result[5];
  my_ulonglong id_value = (my_ulonglong) collection_id;
  my_ulonglong row_id = 0;
  gchar slug[256];
  gchar title[256];
  gchar description[4097];
  signed char public_flag = 0;
  unsigned long slug_length = 0;
  unsigned long title_length = 0;
  unsigned long description_length = 0;
  int fetch_rc = 0;

  *collection = NULL;

  if (stmt == NULL) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to initialize mariadb collection id lookup");
    return FALSE;
  }

  memset(params, 0, sizeof(params));
  memset(result, 0, sizeof(result));
  memset(slug, 0, sizeof(slug));
  memset(title, 0, sizeof(title));
  memset(description, 0, sizeof(description));

  if (mysql_stmt_prepare(stmt,
                         "SELECT id, slug, title, description, is_public FROM collections WHERE id = ? LIMIT 1",
                         (unsigned long) strlen("SELECT id, slug, title, description, is_public FROM collections WHERE id = ? LIMIT 1")) != 0) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to prepare mariadb collection id lookup: %s",
                mysql_stmt_error(stmt));
    mysql_stmt_close(stmt);
    return FALSE;
  }

  params[0].buffer_type = MYSQL_TYPE_LONGLONG;
  params[0].buffer = &id_value;
  params[0].is_unsigned = 1;
  if (mysql_stmt_bind_param(stmt, params) != 0 || mysql_stmt_execute(stmt) != 0) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to execute mariadb collection id lookup: %s",
                mysql_stmt_error(stmt));
    mysql_stmt_close(stmt);
    return FALSE;
  }

  result[0].buffer_type = MYSQL_TYPE_LONGLONG;
  result[0].buffer = &row_id;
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
  result[4].buffer = &public_flag;

  if (mysql_stmt_bind_result(stmt, result) != 0) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to bind mariadb collection id result: %s",
                mysql_stmt_error(stmt));
    mysql_stmt_close(stmt);
    return FALSE;
  }

  fetch_rc = mysql_stmt_fetch(stmt);
  if (fetch_rc == 0 || fetch_rc == MYSQL_DATA_TRUNCATED) {
    slug[MIN(slug_length, sizeof(slug) - 1)] = '\0';
    title[MIN(title_length, sizeof(title) - 1)] = '\0';
    description[MIN(description_length, sizeof(description) - 1)] = '\0';
    *collection = collection_new((gint64) row_id, slug, title, description, public_flag != 0);
  } else if (fetch_rc != MYSQL_NO_DATA) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to fetch mariadb collection by id: %s",
                mysql_stmt_error(stmt));
    mysql_stmt_close(stmt);
    return FALSE;
  }

  mysql_stmt_close(stmt);
  return TRUE;
}

GQuark
philatelist_collection_error_quark(void)
{
  return g_quark_from_static_string("philatelist-collection-error");
}

void
philatelist_collection_free(PhilatelistCollection *collection)
{
  if (collection == NULL) {
    return;
  }

  g_free(collection->slug);
  g_free(collection->title);
  g_free(collection->description);
  g_free(collection);
}

gboolean
philatelist_collection_create(const PhilatelistConfig *config,
                              const gchar *slug,
                              const gchar *title,
                              const gchar *description,
                              gboolean is_public,
                              gint64 *collection_id,
                              GError **error)
{
  NormalizedCollectionInput input;
  PhilatelistDb *db = NULL;
  gboolean ok = FALSE;

  if (collection_id != NULL) {
    *collection_id = 0;
  }

  if (!normalize_collection_input(slug, title, description, &input, error)) {
    return FALSE;
  }

  db = philatelist_db_open(config, error);
  if (db == NULL) {
    normalized_collection_input_clear(&input);
    return FALSE;
  }

  if (db->backend == PHILATELIST_DB_BACKEND_SQLITE) {
    ok = sqlite_create_collection(db, &input, is_public, collection_id, error);
  } else {
    ok = mariadb_create_collection(db, &input, is_public, collection_id, error);
  }

  philatelist_db_close(db);
  normalized_collection_input_clear(&input);
  return ok;
}

GPtrArray *
philatelist_collection_list_public(const PhilatelistConfig *config,
                                   GError **error)
{
  PhilatelistDb *db = philatelist_db_open(config, error);
  GPtrArray *collections = NULL;

  if (db == NULL) {
    return NULL;
  }

  if (db->backend == PHILATELIST_DB_BACKEND_SQLITE) {
    collections = sqlite_list_collections(db, TRUE, error);
  } else {
    collections = mariadb_list_collections(db, TRUE, error);
  }

  philatelist_db_close(db);
  return collections;
}

GPtrArray *
philatelist_collection_list_all(const PhilatelistConfig *config,
                                GError **error)
{
  PhilatelistDb *db = philatelist_db_open(config, error);
  GPtrArray *collections = NULL;

  if (db == NULL) {
    return NULL;
  }

  if (db->backend == PHILATELIST_DB_BACKEND_SQLITE) {
    collections = sqlite_list_collections(db, FALSE, error);
  } else {
    collections = mariadb_list_collections(db, FALSE, error);
  }

  philatelist_db_close(db);
  return collections;
}

gboolean
philatelist_collection_get_public_by_slug(const PhilatelistConfig *config,
                                          const gchar *slug,
                                          PhilatelistCollection **collection,
                                          GError **error)
{
  gchar *normalized_slug = NULL;
  PhilatelistDb *db = NULL;
  gboolean ok = FALSE;

  g_return_val_if_fail(collection != NULL, FALSE);
  *collection = NULL;

  if (!philatelist_input_normalize(slug, 128, &normalized_slug, error)) {
    return FALSE;
  }

  db = philatelist_db_open(config, error);
  if (db == NULL) {
    g_free(normalized_slug);
    return FALSE;
  }

  if (db->backend == PHILATELIST_DB_BACKEND_SQLITE) {
    ok = sqlite_get_collection_by_slug(db, normalized_slug, TRUE, collection, error);
  } else {
    ok = mariadb_get_collection_by_slug(db, normalized_slug, TRUE, collection, error);
  }

  philatelist_db_close(db);
  g_free(normalized_slug);
  return ok;
}

gboolean
philatelist_collection_get_by_slug(const PhilatelistConfig *config,
                                   const gchar *slug,
                                   PhilatelistCollection **collection,
                                   GError **error)
{
  gchar *normalized_slug = NULL;
  PhilatelistDb *db = NULL;
  gboolean ok = FALSE;

  g_return_val_if_fail(collection != NULL, FALSE);
  *collection = NULL;

  if (!philatelist_input_normalize(slug, 128, &normalized_slug, error)) {
    return FALSE;
  }

  db = philatelist_db_open(config, error);
  if (db == NULL) {
    g_free(normalized_slug);
    return FALSE;
  }

  if (db->backend == PHILATELIST_DB_BACKEND_SQLITE) {
    ok = sqlite_get_collection_by_slug(db, normalized_slug, FALSE, collection, error);
  } else {
    ok = mariadb_get_collection_by_slug(db, normalized_slug, FALSE, collection, error);
  }

  philatelist_db_close(db);
  g_free(normalized_slug);
  return ok;
}

gboolean
philatelist_collection_get_by_id(const PhilatelistConfig *config,
                                 gint64 collection_id,
                                 PhilatelistCollection **collection,
                                 GError **error)
{
  PhilatelistDb *db = philatelist_db_open(config, error);
  gboolean ok = FALSE;

  g_return_val_if_fail(collection != NULL, FALSE);
  *collection = NULL;

  if (db == NULL) {
    return FALSE;
  }

  if (db->backend == PHILATELIST_DB_BACKEND_SQLITE) {
    ok = sqlite_get_collection_by_id(db, collection_id, collection, error);
  } else {
    ok = mariadb_get_collection_by_id(db, collection_id, collection, error);
  }

  philatelist_db_close(db);
  return ok;
}
