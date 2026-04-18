#include "philatelist/stamp.h"

#include "db_internal.h"
#include "philatelist/input.h"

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

static PhilatelistStamp *
stamp_new(gint64 id,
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
sqlite_collection_exists(PhilatelistDb *db,
                         gint64 collection_id,
                         gboolean public_only,
                         gboolean *exists,
                         GError **error)
{
  sqlite3_stmt *stmt = NULL;
  const gchar *sql = public_only
    ? "SELECT 1 FROM collections WHERE id = ? AND is_public = 1 LIMIT 1"
    : "SELECT 1 FROM collections WHERE id = ? LIMIT 1";
  int rc = SQLITE_ERROR;

  *exists = FALSE;

  rc = sqlite3_prepare_v2(db->handle.sqlite, sql, -1, &stmt, NULL);
  if (rc != SQLITE_OK) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to prepare sqlite collection existence lookup");
    return FALSE;
  }

  sqlite3_bind_int64(stmt, 1, collection_id);
  rc = sqlite3_step(stmt);
  if (rc == SQLITE_ROW) {
    *exists = TRUE;
  } else if (rc != SQLITE_DONE) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to fetch sqlite collection existence");
    sqlite3_finalize(stmt);
    return FALSE;
  }

  sqlite3_finalize(stmt);
  return TRUE;
}

static gboolean
sqlite_create_stamp(PhilatelistDb *db,
                    gint64 collection_id,
                    const NormalizedStampInput *input,
                    gint64 *stamp_id,
                    GError **error)
{
  sqlite3_stmt *stmt = NULL;
  gboolean collection_exists = FALSE;
  int rc = SQLITE_ERROR;

  if (!sqlite_collection_exists(db, collection_id, FALSE, &collection_exists, error)) {
    return FALSE;
  }

  if (!collection_exists) {
    g_set_error(error,
                PHILATELIST_STAMP_ERROR,
                PHILATELIST_STAMP_ERROR_COLLECTION_NOT_FOUND,
                "collection does not exist");
    return FALSE;
  }

  rc = sqlite3_prepare_v2(db->handle.sqlite,
                          "INSERT INTO stamps(collection_id, title, description, image_path) VALUES (?, ?, ?, ?)",
                          -1,
                          &stmt,
                          NULL);
  if (rc != SQLITE_OK) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to prepare sqlite stamp insert");
    return FALSE;
  }

  sqlite3_bind_int64(stmt, 1, collection_id);
  sqlite3_bind_text(stmt, 2, input->title, -1, SQLITE_TRANSIENT);
  sqlite3_bind_text(stmt, 3, input->description, -1, SQLITE_TRANSIENT);
  sqlite3_bind_text(stmt, 4, input->image_path, -1, SQLITE_TRANSIENT);
  rc = sqlite3_step(stmt);
  if (rc != SQLITE_DONE) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to insert sqlite stamp");
    sqlite3_finalize(stmt);
    return FALSE;
  }

  if (stamp_id != NULL) {
    *stamp_id = sqlite3_last_insert_rowid(db->handle.sqlite);
  }

  sqlite3_finalize(stmt);
  return TRUE;
}

static GPtrArray *
sqlite_list_stamps_for_collection(PhilatelistDb *db,
                                  gint64 collection_id,
                                  GError **error)
{
  sqlite3_stmt *stmt = NULL;
  GPtrArray *stamps = g_ptr_array_new_with_free_func((GDestroyNotify) philatelist_stamp_free);
  int rc = SQLITE_ERROR;

  rc = sqlite3_prepare_v2(db->handle.sqlite,
                          "SELECT id, collection_id, title, description, image_path "
                          "FROM stamps WHERE collection_id = ? ORDER BY id ASC",
                          -1,
                          &stmt,
                          NULL);
  if (rc != SQLITE_OK) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to prepare sqlite stamp list");
    g_ptr_array_unref(stamps);
    return NULL;
  }

  sqlite3_bind_int64(stmt, 1, collection_id);
  while ((rc = sqlite3_step(stmt)) == SQLITE_ROW) {
    g_ptr_array_add(stamps,
                    stamp_new(sqlite3_column_int64(stmt, 0),
                              sqlite3_column_int64(stmt, 1),
                              (const gchar *) sqlite3_column_text(stmt, 2),
                              (const gchar *) sqlite3_column_text(stmt, 3),
                              (const gchar *) sqlite3_column_text(stmt, 4)));
  }

  if (rc != SQLITE_DONE) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to fetch sqlite stamp list");
    sqlite3_finalize(stmt);
    g_ptr_array_unref(stamps);
    return NULL;
  }

  sqlite3_finalize(stmt);
  return stamps;
}

static gboolean
sqlite_get_stamp_by_id(PhilatelistDb *db,
                       gint64 stamp_id,
                       gboolean public_only,
                       PhilatelistStamp **stamp,
                       GError **error)
{
  sqlite3_stmt *stmt = NULL;
  const gchar *sql = public_only
    ? "SELECT stamps.id, stamps.collection_id, stamps.title, stamps.description, stamps.image_path "
      "FROM stamps JOIN collections ON collections.id = stamps.collection_id "
      "WHERE stamps.id = ? AND collections.is_public = 1 LIMIT 1"
    : "SELECT id, collection_id, title, description, image_path FROM stamps WHERE id = ? LIMIT 1";
  int rc = SQLITE_ERROR;

  *stamp = NULL;

  rc = sqlite3_prepare_v2(db->handle.sqlite, sql, -1, &stmt, NULL);
  if (rc != SQLITE_OK) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to prepare sqlite stamp lookup");
    return FALSE;
  }

  sqlite3_bind_int64(stmt, 1, stamp_id);
  rc = sqlite3_step(stmt);
  if (rc == SQLITE_ROW) {
    *stamp = stamp_new(sqlite3_column_int64(stmt, 0),
                       sqlite3_column_int64(stmt, 1),
                       (const gchar *) sqlite3_column_text(stmt, 2),
                       (const gchar *) sqlite3_column_text(stmt, 3),
                       (const gchar *) sqlite3_column_text(stmt, 4));
  } else if (rc != SQLITE_DONE) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to fetch sqlite stamp");
    sqlite3_finalize(stmt);
    return FALSE;
  }

  sqlite3_finalize(stmt);
  return TRUE;
}

static gboolean
mariadb_collection_exists(PhilatelistDb *db,
                          gint64 collection_id,
                          gboolean public_only,
                          gboolean *exists,
                          GError **error)
{
  MYSQL_STMT *stmt = mysql_stmt_init(db->handle.mariadb);
  MYSQL_BIND params[1];
  MYSQL_BIND result[1];
  my_ulonglong id_value = (my_ulonglong) collection_id;
  int found = 0;
  int fetch_rc = 0;
  const gchar *sql = public_only
    ? "SELECT 1 FROM collections WHERE id = ? AND is_public = 1 LIMIT 1"
    : "SELECT 1 FROM collections WHERE id = ? LIMIT 1";

  *exists = FALSE;

  if (stmt == NULL) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to initialize mariadb collection existence lookup");
    return FALSE;
  }

  memset(params, 0, sizeof(params));
  memset(result, 0, sizeof(result));

  if (mysql_stmt_prepare(stmt, sql, (unsigned long) strlen(sql)) != 0) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to prepare mariadb collection existence lookup: %s",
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
                "failed to execute mariadb collection existence lookup: %s",
                mysql_stmt_error(stmt));
    mysql_stmt_close(stmt);
    return FALSE;
  }

  result[0].buffer_type = MYSQL_TYPE_LONG;
  result[0].buffer = &found;
  if (mysql_stmt_bind_result(stmt, result) != 0) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to bind mariadb collection existence result: %s",
                mysql_stmt_error(stmt));
    mysql_stmt_close(stmt);
    return FALSE;
  }

  fetch_rc = mysql_stmt_fetch(stmt);
  if (fetch_rc == 0) {
    *exists = found == 1;
  } else if (fetch_rc != MYSQL_NO_DATA) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to fetch mariadb collection existence: %s",
                mysql_stmt_error(stmt));
    mysql_stmt_close(stmt);
    return FALSE;
  }

  mysql_stmt_close(stmt);
  return TRUE;
}

static gboolean
mariadb_create_stamp(PhilatelistDb *db,
                     gint64 collection_id,
                     const NormalizedStampInput *input,
                     gint64 *stamp_id,
                     GError **error)
{
  MYSQL_STMT *stmt = mysql_stmt_init(db->handle.mariadb);
  MYSQL_BIND params[4];
  my_ulonglong id_value = (my_ulonglong) collection_id;
  unsigned long title_length = (unsigned long) strlen(input->title);
  unsigned long description_length = (unsigned long) strlen(input->description);
  unsigned long image_length = (unsigned long) strlen(input->image_path);
  gboolean exists = FALSE;

  if (!mariadb_collection_exists(db, collection_id, FALSE, &exists, error)) {
    return FALSE;
  }

  if (!exists) {
    g_set_error(error,
                PHILATELIST_STAMP_ERROR,
                PHILATELIST_STAMP_ERROR_COLLECTION_NOT_FOUND,
                "collection does not exist");
    return FALSE;
  }

  if (stmt == NULL) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to initialize mariadb stamp insert");
    return FALSE;
  }

  memset(params, 0, sizeof(params));
  if (mysql_stmt_prepare(stmt,
                         "INSERT INTO stamps(collection_id, title, description, image_path) VALUES (?, ?, ?, ?)",
                         (unsigned long) strlen("INSERT INTO stamps(collection_id, title, description, image_path) VALUES (?, ?, ?, ?)")) != 0) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to prepare mariadb stamp insert: %s",
                mysql_stmt_error(stmt));
    mysql_stmt_close(stmt);
    return FALSE;
  }

  params[0].buffer_type = MYSQL_TYPE_LONGLONG;
  params[0].buffer = &id_value;
  params[0].is_unsigned = 1;
  params[1].buffer_type = MYSQL_TYPE_STRING;
  params[1].buffer = (char *) input->title;
  params[1].buffer_length = title_length;
  params[1].length = &title_length;
  params[2].buffer_type = MYSQL_TYPE_STRING;
  params[2].buffer = (char *) input->description;
  params[2].buffer_length = description_length;
  params[2].length = &description_length;
  params[3].buffer_type = MYSQL_TYPE_STRING;
  params[3].buffer = (char *) input->image_path;
  params[3].buffer_length = image_length;
  params[3].length = &image_length;

  if (mysql_stmt_bind_param(stmt, params) != 0 || mysql_stmt_execute(stmt) != 0) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to insert mariadb stamp: %s",
                mysql_stmt_error(stmt));
    mysql_stmt_close(stmt);
    return FALSE;
  }

  if (stamp_id != NULL) {
    *stamp_id = (gint64) mysql_insert_id(db->handle.mariadb);
  }

  mysql_stmt_close(stmt);
  return TRUE;
}

static GPtrArray *
mariadb_list_stamps_for_collection(PhilatelistDb *db,
                                   gint64 collection_id,
                                   GError **error)
{
  MYSQL_STMT *stmt = mysql_stmt_init(db->handle.mariadb);
  MYSQL_BIND params[1];
  MYSQL_BIND result[5];
  my_ulonglong id_value = (my_ulonglong) collection_id;
  my_ulonglong stamp_id = 0;
  my_ulonglong row_collection_id = 0;
  gchar title[256];
  gchar description[4097];
  gchar image_path[1025];
  unsigned long title_length = 0;
  unsigned long description_length = 0;
  unsigned long image_length = 0;
  int fetch_rc = 0;
  GPtrArray *stamps = g_ptr_array_new_with_free_func((GDestroyNotify) philatelist_stamp_free);

  if (stmt == NULL) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to initialize mariadb stamp list");
    g_ptr_array_unref(stamps);
    return NULL;
  }

  memset(params, 0, sizeof(params));
  memset(result, 0, sizeof(result));
  memset(title, 0, sizeof(title));
  memset(description, 0, sizeof(description));
  memset(image_path, 0, sizeof(image_path));

  if (mysql_stmt_prepare(stmt,
                         "SELECT id, collection_id, title, description, image_path "
                         "FROM stamps WHERE collection_id = ? ORDER BY id ASC",
                         (unsigned long) strlen("SELECT id, collection_id, title, description, image_path "
                                                "FROM stamps WHERE collection_id = ? ORDER BY id ASC")) != 0) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to prepare mariadb stamp list: %s",
                mysql_stmt_error(stmt));
    mysql_stmt_close(stmt);
    g_ptr_array_unref(stamps);
    return NULL;
  }

  params[0].buffer_type = MYSQL_TYPE_LONGLONG;
  params[0].buffer = &id_value;
  params[0].is_unsigned = 1;
  if (mysql_stmt_bind_param(stmt, params) != 0 || mysql_stmt_execute(stmt) != 0) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to query mariadb stamp list: %s",
                mysql_stmt_error(stmt));
    mysql_stmt_close(stmt);
    g_ptr_array_unref(stamps);
    return NULL;
  }

  result[0].buffer_type = MYSQL_TYPE_LONGLONG;
  result[0].buffer = &stamp_id;
  result[0].is_unsigned = 1;
  result[1].buffer_type = MYSQL_TYPE_LONGLONG;
  result[1].buffer = &row_collection_id;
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
                "failed to bind mariadb stamp list result: %s",
                mysql_stmt_error(stmt));
    mysql_stmt_close(stmt);
    g_ptr_array_unref(stamps);
    return NULL;
  }

  while ((fetch_rc = mysql_stmt_fetch(stmt)) == 0 || fetch_rc == MYSQL_DATA_TRUNCATED) {
    title[MIN(title_length, sizeof(title) - 1)] = '\0';
    description[MIN(description_length, sizeof(description) - 1)] = '\0';
    image_path[MIN(image_length, sizeof(image_path) - 1)] = '\0';
    g_ptr_array_add(stamps,
                    stamp_new((gint64) stamp_id,
                              (gint64) row_collection_id,
                              title,
                              description,
                              image_path));
  }

  if (fetch_rc != MYSQL_NO_DATA) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to fetch mariadb stamp list: %s",
                mysql_stmt_error(stmt));
    mysql_stmt_close(stmt);
    g_ptr_array_unref(stamps);
    return NULL;
  }

  mysql_stmt_close(stmt);
  return stamps;
}

static gboolean
mariadb_get_stamp_by_id(PhilatelistDb *db,
                        gint64 stamp_id,
                        gboolean public_only,
                        PhilatelistStamp **stamp,
                        GError **error)
{
  MYSQL_STMT *stmt = mysql_stmt_init(db->handle.mariadb);
  MYSQL_BIND params[1];
  MYSQL_BIND result[5];
  my_ulonglong id_value = (my_ulonglong) stamp_id;
  my_ulonglong row_id = 0;
  my_ulonglong collection_id = 0;
  gchar title[256];
  gchar description[4097];
  gchar image_path[1025];
  unsigned long title_length = 0;
  unsigned long description_length = 0;
  unsigned long image_length = 0;
  int fetch_rc = 0;
  const gchar *sql = public_only
    ? "SELECT stamps.id, stamps.collection_id, stamps.title, stamps.description, stamps.image_path "
      "FROM stamps JOIN collections ON collections.id = stamps.collection_id "
      "WHERE stamps.id = ? AND collections.is_public = 1 LIMIT 1"
    : "SELECT id, collection_id, title, description, image_path FROM stamps WHERE id = ? LIMIT 1";

  *stamp = NULL;

  if (stmt == NULL) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to initialize mariadb stamp lookup");
    return FALSE;
  }

  memset(params, 0, sizeof(params));
  memset(result, 0, sizeof(result));
  memset(title, 0, sizeof(title));
  memset(description, 0, sizeof(description));
  memset(image_path, 0, sizeof(image_path));

  if (mysql_stmt_prepare(stmt, sql, (unsigned long) strlen(sql)) != 0) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to prepare mariadb stamp lookup: %s",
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
                "failed to execute mariadb stamp lookup: %s",
                mysql_stmt_error(stmt));
    mysql_stmt_close(stmt);
    return FALSE;
  }

  result[0].buffer_type = MYSQL_TYPE_LONGLONG;
  result[0].buffer = &row_id;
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
                "failed to bind mariadb stamp lookup result: %s",
                mysql_stmt_error(stmt));
    mysql_stmt_close(stmt);
    return FALSE;
  }

  fetch_rc = mysql_stmt_fetch(stmt);
  if (fetch_rc == 0 || fetch_rc == MYSQL_DATA_TRUNCATED) {
    title[MIN(title_length, sizeof(title) - 1)] = '\0';
    description[MIN(description_length, sizeof(description) - 1)] = '\0';
    image_path[MIN(image_length, sizeof(image_path) - 1)] = '\0';
    *stamp = stamp_new((gint64) row_id,
                       (gint64) collection_id,
                       title,
                       description,
                       image_path);
  } else if (fetch_rc != MYSQL_NO_DATA) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to fetch mariadb stamp lookup: %s",
                mysql_stmt_error(stmt));
    mysql_stmt_close(stmt);
    return FALSE;
  }

  mysql_stmt_close(stmt);
  return TRUE;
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
  PhilatelistDb *db = NULL;
  gboolean ok = FALSE;

  if (stamp_id != NULL) {
    *stamp_id = 0;
  }

  if (!normalize_stamp_input(title, description, image_path, &input, error)) {
    return FALSE;
  }

  db = philatelist_db_open(config, error);
  if (db == NULL) {
    normalized_stamp_input_clear(&input);
    return FALSE;
  }

  if (db->backend == PHILATELIST_DB_BACKEND_SQLITE) {
    ok = sqlite_create_stamp(db, collection_id, &input, stamp_id, error);
  } else {
    ok = mariadb_create_stamp(db, collection_id, &input, stamp_id, error);
  }

  philatelist_db_close(db);
  normalized_stamp_input_clear(&input);
  return ok;
}

GPtrArray *
philatelist_stamp_list_for_collection(const PhilatelistConfig *config,
                                      gint64 collection_id,
                                      GError **error)
{
  PhilatelistDb *db = philatelist_db_open(config, error);
  GPtrArray *stamps = NULL;

  if (db == NULL) {
    return NULL;
  }

  if (db->backend == PHILATELIST_DB_BACKEND_SQLITE) {
    stamps = sqlite_list_stamps_for_collection(db, collection_id, error);
  } else {
    stamps = mariadb_list_stamps_for_collection(db, collection_id, error);
  }

  philatelist_db_close(db);
  return stamps;
}

gboolean
philatelist_stamp_get_by_id(const PhilatelistConfig *config,
                            gint64 stamp_id,
                            PhilatelistStamp **stamp,
                            GError **error)
{
  PhilatelistDb *db = philatelist_db_open(config, error);
  gboolean ok = FALSE;

  g_return_val_if_fail(stamp != NULL, FALSE);
  *stamp = NULL;

  if (db == NULL) {
    return FALSE;
  }

  if (db->backend == PHILATELIST_DB_BACKEND_SQLITE) {
    ok = sqlite_get_stamp_by_id(db, stamp_id, FALSE, stamp, error);
  } else {
    ok = mariadb_get_stamp_by_id(db, stamp_id, FALSE, stamp, error);
  }

  philatelist_db_close(db);
  return ok;
}

gboolean
philatelist_stamp_get_public_by_id(const PhilatelistConfig *config,
                                   gint64 stamp_id,
                                   PhilatelistStamp **stamp,
                                   GError **error)
{
  PhilatelistDb *db = philatelist_db_open(config, error);
  gboolean ok = FALSE;

  g_return_val_if_fail(stamp != NULL, FALSE);
  *stamp = NULL;

  if (db == NULL) {
    return FALSE;
  }

  if (db->backend == PHILATELIST_DB_BACKEND_SQLITE) {
    ok = sqlite_get_stamp_by_id(db, stamp_id, TRUE, stamp, error);
  } else {
    ok = mariadb_get_stamp_by_id(db, stamp_id, TRUE, stamp, error);
  }

  philatelist_db_close(db);
  return ok;
}
