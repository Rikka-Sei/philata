#include "philatelist/tag.h"

#include "db_internal.h"
#include "philatelist/input.h"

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
tag_new(gint64 id,
        const gchar *category,
        const gchar *value)
{
  PhilatelistTag *tag = g_new0(PhilatelistTag, 1);

  tag->id = id;
  tag->category = g_strdup(category != NULL ? category : "");
  tag->value = g_strdup(value != NULL ? value : "");
  return tag;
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
sqlite_stamp_exists(PhilatelistDb *db,
                    gint64 stamp_id,
                    gboolean *exists,
                    GError **error)
{
  sqlite3_stmt *stmt = NULL;
  int rc = SQLITE_ERROR;

  *exists = FALSE;

  rc = sqlite3_prepare_v2(db->handle.sqlite,
                          "SELECT 1 FROM stamps WHERE id = ? LIMIT 1",
                          -1,
                          &stmt,
                          NULL);
  if (rc != SQLITE_OK) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to prepare sqlite stamp existence lookup");
    return FALSE;
  }

  sqlite3_bind_int64(stmt, 1, stamp_id);
  rc = sqlite3_step(stmt);
  if (rc == SQLITE_ROW) {
    *exists = TRUE;
  } else if (rc != SQLITE_DONE) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to fetch sqlite stamp existence");
    sqlite3_finalize(stmt);
    return FALSE;
  }

  sqlite3_finalize(stmt);
  return TRUE;
}

static gboolean
sqlite_find_tag_id(PhilatelistDb *db,
                   const gchar *category,
                   const gchar *value,
                   gint64 *tag_id,
                   GError **error)
{
  sqlite3_stmt *stmt = NULL;
  int rc = SQLITE_ERROR;

  *tag_id = 0;

  rc = sqlite3_prepare_v2(db->handle.sqlite,
                          "SELECT id FROM tags WHERE category = ? AND value = ? LIMIT 1",
                          -1,
                          &stmt,
                          NULL);
  if (rc != SQLITE_OK) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to prepare sqlite tag lookup");
    return FALSE;
  }

  sqlite3_bind_text(stmt, 1, category, -1, SQLITE_TRANSIENT);
  sqlite3_bind_text(stmt, 2, value, -1, SQLITE_TRANSIENT);
  rc = sqlite3_step(stmt);
  if (rc == SQLITE_ROW) {
    *tag_id = sqlite3_column_int64(stmt, 0);
  } else if (rc != SQLITE_DONE) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to fetch sqlite tag id");
    sqlite3_finalize(stmt);
    return FALSE;
  }

  sqlite3_finalize(stmt);
  return TRUE;
}

static gboolean
sqlite_create_tag_if_missing(PhilatelistDb *db,
                             const gchar *category,
                             const gchar *value,
                             gint64 *tag_id,
                             GError **error)
{
  sqlite3_stmt *stmt = NULL;
  int rc = SQLITE_ERROR;

  if (!sqlite_find_tag_id(db, category, value, tag_id, error)) {
    return FALSE;
  }

  if (*tag_id != 0) {
    return TRUE;
  }

  rc = sqlite3_prepare_v2(db->handle.sqlite,
                          "INSERT INTO tags(category, value) VALUES (?, ?)",
                          -1,
                          &stmt,
                          NULL);
  if (rc != SQLITE_OK) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to prepare sqlite tag insert");
    return FALSE;
  }

  sqlite3_bind_text(stmt, 1, category, -1, SQLITE_TRANSIENT);
  sqlite3_bind_text(stmt, 2, value, -1, SQLITE_TRANSIENT);
  rc = sqlite3_step(stmt);
  if (rc != SQLITE_DONE && rc != SQLITE_CONSTRAINT) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to insert sqlite tag");
    sqlite3_finalize(stmt);
    return FALSE;
  }
  sqlite3_finalize(stmt);

  return sqlite_find_tag_id(db, category, value, tag_id, error);
}

static gboolean
sqlite_attach_tag_to_stamp(PhilatelistDb *db,
                           gint64 stamp_id,
                           gint64 tag_id,
                           GError **error)
{
  sqlite3_stmt *stmt = NULL;
  int rc = SQLITE_ERROR;

  rc = sqlite3_prepare_v2(db->handle.sqlite,
                          "INSERT OR IGNORE INTO stamp_tags(stamp_id, tag_id) VALUES (?, ?)",
                          -1,
                          &stmt,
                          NULL);
  if (rc != SQLITE_OK) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to prepare sqlite stamp tag insert");
    return FALSE;
  }

  sqlite3_bind_int64(stmt, 1, stamp_id);
  sqlite3_bind_int64(stmt, 2, tag_id);
  rc = sqlite3_step(stmt);
  if (rc != SQLITE_DONE) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to attach sqlite tag to stamp");
    sqlite3_finalize(stmt);
    return FALSE;
  }

  sqlite3_finalize(stmt);
  return TRUE;
}

static GPtrArray *
sqlite_list_tags_for_stamp(PhilatelistDb *db,
                           gint64 stamp_id,
                           GError **error)
{
  sqlite3_stmt *stmt = NULL;
  GPtrArray *tags = g_ptr_array_new_with_free_func((GDestroyNotify) philatelist_tag_free);
  int rc = SQLITE_ERROR;

  rc = sqlite3_prepare_v2(db->handle.sqlite,
                          "SELECT tags.id, tags.category, tags.value "
                          "FROM tags JOIN stamp_tags ON stamp_tags.tag_id = tags.id "
                          "WHERE stamp_tags.stamp_id = ? ORDER BY tags.category ASC, tags.value ASC",
                          -1,
                          &stmt,
                          NULL);
  if (rc != SQLITE_OK) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to prepare sqlite tag list for stamp");
    g_ptr_array_unref(tags);
    return NULL;
  }

  sqlite3_bind_int64(stmt, 1, stamp_id);
  while ((rc = sqlite3_step(stmt)) == SQLITE_ROW) {
    g_ptr_array_add(tags,
                    tag_new(sqlite3_column_int64(stmt, 0),
                            (const gchar *) sqlite3_column_text(stmt, 1),
                            (const gchar *) sqlite3_column_text(stmt, 2)));
  }

  if (rc != SQLITE_DONE) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to fetch sqlite tags for stamp");
    sqlite3_finalize(stmt);
    g_ptr_array_unref(tags);
    return NULL;
  }

  sqlite3_finalize(stmt);
  return tags;
}

static GPtrArray *
sqlite_list_all_tags(PhilatelistDb *db,
                     GError **error)
{
  sqlite3_stmt *stmt = NULL;
  GPtrArray *tags = g_ptr_array_new_with_free_func((GDestroyNotify) philatelist_tag_free);
  int rc = SQLITE_ERROR;

  rc = sqlite3_prepare_v2(db->handle.sqlite,
                          "SELECT id, category, value FROM tags ORDER BY category ASC, value ASC",
                          -1,
                          &stmt,
                          NULL);
  if (rc != SQLITE_OK) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to prepare sqlite tag list");
    g_ptr_array_unref(tags);
    return NULL;
  }

  while ((rc = sqlite3_step(stmt)) == SQLITE_ROW) {
    g_ptr_array_add(tags,
                    tag_new(sqlite3_column_int64(stmt, 0),
                            (const gchar *) sqlite3_column_text(stmt, 1),
                            (const gchar *) sqlite3_column_text(stmt, 2)));
  }

  if (rc != SQLITE_DONE) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to fetch sqlite tags");
    sqlite3_finalize(stmt);
    g_ptr_array_unref(tags);
    return NULL;
  }

  sqlite3_finalize(stmt);
  return tags;
}

static gboolean
sqlite_find_tag(PhilatelistDb *db,
                const gchar *category,
                const gchar *value,
                PhilatelistTag **tag,
                GError **error)
{
  gint64 tag_id = 0;

  *tag = NULL;

  if (!sqlite_find_tag_id(db, category, value, &tag_id, error)) {
    return FALSE;
  }

  if (tag_id != 0) {
    *tag = tag_new(tag_id, category, value);
  }

  return TRUE;
}

static GPtrArray *
sqlite_list_public_stamps_by_tag(PhilatelistDb *db,
                                 const gchar *category,
                                 const gchar *value,
                                 GError **error)
{
  sqlite3_stmt *stmt = NULL;
  GPtrArray *stamps = g_ptr_array_new_with_free_func((GDestroyNotify) philatelist_stamp_free);
  int rc = SQLITE_ERROR;

  rc = sqlite3_prepare_v2(db->handle.sqlite,
                          "SELECT stamps.id, stamps.collection_id, stamps.title, stamps.description, stamps.image_path "
                          "FROM stamps "
                          "JOIN collections ON collections.id = stamps.collection_id "
                          "JOIN stamp_tags ON stamp_tags.stamp_id = stamps.id "
                          "JOIN tags ON tags.id = stamp_tags.tag_id "
                          "WHERE collections.is_public = 1 AND tags.category = ? AND tags.value = ? "
                          "ORDER BY stamps.id ASC",
                          -1,
                          &stmt,
                          NULL);
  if (rc != SQLITE_OK) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to prepare sqlite public stamp list by tag");
    g_ptr_array_unref(stamps);
    return NULL;
  }

  sqlite3_bind_text(stmt, 1, category, -1, SQLITE_TRANSIENT);
  sqlite3_bind_text(stmt, 2, value, -1, SQLITE_TRANSIENT);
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
                "failed to fetch sqlite public stamps by tag");
    sqlite3_finalize(stmt);
    g_ptr_array_unref(stamps);
    return NULL;
  }

  sqlite3_finalize(stmt);
  return stamps;
}

static gboolean
mariadb_stamp_exists(PhilatelistDb *db,
                     gint64 stamp_id,
                     gboolean *exists,
                     GError **error)
{
  MYSQL_STMT *stmt = mysql_stmt_init(db->handle.mariadb);
  MYSQL_BIND params[1];
  MYSQL_BIND result[1];
  my_ulonglong id_value = (my_ulonglong) stamp_id;
  int found = 0;
  int fetch_rc = 0;

  *exists = FALSE;

  if (stmt == NULL) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to initialize mariadb stamp existence lookup");
    return FALSE;
  }

  memset(params, 0, sizeof(params));
  memset(result, 0, sizeof(result));

  if (mysql_stmt_prepare(stmt,
                         "SELECT 1 FROM stamps WHERE id = ? LIMIT 1",
                         (unsigned long) strlen("SELECT 1 FROM stamps WHERE id = ? LIMIT 1")) != 0) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to prepare mariadb stamp existence lookup: %s",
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
                "failed to execute mariadb stamp existence lookup: %s",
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
                "failed to bind mariadb stamp existence result: %s",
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
                "failed to fetch mariadb stamp existence: %s",
                mysql_stmt_error(stmt));
    mysql_stmt_close(stmt);
    return FALSE;
  }

  mysql_stmt_close(stmt);
  return TRUE;
}

static gboolean
mariadb_find_tag_id(PhilatelistDb *db,
                    const gchar *category,
                    const gchar *value,
                    gint64 *tag_id,
                    GError **error)
{
  MYSQL_STMT *stmt = mysql_stmt_init(db->handle.mariadb);
  MYSQL_BIND params[2];
  MYSQL_BIND result[1];
  unsigned long category_length = (unsigned long) strlen(category);
  unsigned long value_length = (unsigned long) strlen(value);
  my_ulonglong id_value = 0;
  int fetch_rc = 0;

  *tag_id = 0;

  if (stmt == NULL) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to initialize mariadb tag lookup");
    return FALSE;
  }

  memset(params, 0, sizeof(params));
  memset(result, 0, sizeof(result));

  if (mysql_stmt_prepare(stmt,
                         "SELECT id FROM tags WHERE category = ? AND value = ? LIMIT 1",
                         (unsigned long) strlen("SELECT id FROM tags WHERE category = ? AND value = ? LIMIT 1")) != 0) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to prepare mariadb tag lookup: %s",
                mysql_stmt_error(stmt));
    mysql_stmt_close(stmt);
    return FALSE;
  }

  params[0].buffer_type = MYSQL_TYPE_STRING;
  params[0].buffer = (char *) category;
  params[0].buffer_length = category_length;
  params[0].length = &category_length;
  params[1].buffer_type = MYSQL_TYPE_STRING;
  params[1].buffer = (char *) value;
  params[1].buffer_length = value_length;
  params[1].length = &value_length;
  if (mysql_stmt_bind_param(stmt, params) != 0 || mysql_stmt_execute(stmt) != 0) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to execute mariadb tag lookup: %s",
                mysql_stmt_error(stmt));
    mysql_stmt_close(stmt);
    return FALSE;
  }

  result[0].buffer_type = MYSQL_TYPE_LONGLONG;
  result[0].buffer = &id_value;
  result[0].is_unsigned = 1;
  if (mysql_stmt_bind_result(stmt, result) != 0) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to bind mariadb tag lookup result: %s",
                mysql_stmt_error(stmt));
    mysql_stmt_close(stmt);
    return FALSE;
  }

  fetch_rc = mysql_stmt_fetch(stmt);
  if (fetch_rc == 0) {
    *tag_id = (gint64) id_value;
  } else if (fetch_rc != MYSQL_NO_DATA) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to fetch mariadb tag id: %s",
                mysql_stmt_error(stmt));
    mysql_stmt_close(stmt);
    return FALSE;
  }

  mysql_stmt_close(stmt);
  return TRUE;
}

static gboolean
mariadb_create_tag_if_missing(PhilatelistDb *db,
                              const gchar *category,
                              const gchar *value,
                              gint64 *tag_id,
                              GError **error)
{
  MYSQL_STMT *stmt = mysql_stmt_init(db->handle.mariadb);
  MYSQL_BIND params[2];
  unsigned long category_length = (unsigned long) strlen(category);
  unsigned long value_length = (unsigned long) strlen(value);

  if (!mariadb_find_tag_id(db, category, value, tag_id, error)) {
    return FALSE;
  }

  if (*tag_id != 0) {
    return TRUE;
  }

  if (stmt == NULL) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to initialize mariadb tag insert");
    return FALSE;
  }

  memset(params, 0, sizeof(params));
  if (mysql_stmt_prepare(stmt,
                         "INSERT INTO tags(category, value) VALUES (?, ?)",
                         (unsigned long) strlen("INSERT INTO tags(category, value) VALUES (?, ?)")) != 0) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to prepare mariadb tag insert: %s",
                mysql_stmt_error(stmt));
    mysql_stmt_close(stmt);
    return FALSE;
  }

  params[0].buffer_type = MYSQL_TYPE_STRING;
  params[0].buffer = (char *) category;
  params[0].buffer_length = category_length;
  params[0].length = &category_length;
  params[1].buffer_type = MYSQL_TYPE_STRING;
  params[1].buffer = (char *) value;
  params[1].buffer_length = value_length;
  params[1].length = &value_length;
  if (mysql_stmt_bind_param(stmt, params) != 0 || mysql_stmt_execute(stmt) != 0) {
    if (mysql_stmt_errno(stmt) != 1062) {
      g_set_error(error,
                  PHILATELIST_DB_ERROR,
                  PHILATELIST_DB_ERROR_QUERY_FAILED,
                  "failed to insert mariadb tag: %s",
                  mysql_stmt_error(stmt));
      mysql_stmt_close(stmt);
      return FALSE;
    }
  }

  mysql_stmt_close(stmt);
  return mariadb_find_tag_id(db, category, value, tag_id, error);
}

static gboolean
mariadb_attach_tag_to_stamp(PhilatelistDb *db,
                            gint64 stamp_id,
                            gint64 tag_id,
                            GError **error)
{
  MYSQL_STMT *stmt = mysql_stmt_init(db->handle.mariadb);
  MYSQL_BIND params[2];
  my_ulonglong stamp_value = (my_ulonglong) stamp_id;
  my_ulonglong tag_value = (my_ulonglong) tag_id;

  if (stmt == NULL) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to initialize mariadb stamp tag insert");
    return FALSE;
  }

  memset(params, 0, sizeof(params));
  if (mysql_stmt_prepare(stmt,
                         "INSERT IGNORE INTO stamp_tags(stamp_id, tag_id) VALUES (?, ?)",
                         (unsigned long) strlen("INSERT IGNORE INTO stamp_tags(stamp_id, tag_id) VALUES (?, ?)")) != 0) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to prepare mariadb stamp tag insert: %s",
                mysql_stmt_error(stmt));
    mysql_stmt_close(stmt);
    return FALSE;
  }

  params[0].buffer_type = MYSQL_TYPE_LONGLONG;
  params[0].buffer = &stamp_value;
  params[0].is_unsigned = 1;
  params[1].buffer_type = MYSQL_TYPE_LONGLONG;
  params[1].buffer = &tag_value;
  params[1].is_unsigned = 1;

  if (mysql_stmt_bind_param(stmt, params) != 0 || mysql_stmt_execute(stmt) != 0) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to attach mariadb tag to stamp: %s",
                mysql_stmt_error(stmt));
    mysql_stmt_close(stmt);
    return FALSE;
  }

  mysql_stmt_close(stmt);
  return TRUE;
}

static GPtrArray *
mariadb_list_tags_for_stamp(PhilatelistDb *db,
                            gint64 stamp_id,
                            GError **error)
{
  MYSQL_STMT *stmt = mysql_stmt_init(db->handle.mariadb);
  MYSQL_BIND params[1];
  MYSQL_BIND result[3];
  my_ulonglong stamp_value = (my_ulonglong) stamp_id;
  my_ulonglong tag_id = 0;
  gchar category[129];
  gchar value[256];
  unsigned long category_length = 0;
  unsigned long value_length = 0;
  int fetch_rc = 0;
  GPtrArray *tags = g_ptr_array_new_with_free_func((GDestroyNotify) philatelist_tag_free);

  if (stmt == NULL) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to initialize mariadb tag list for stamp");
    g_ptr_array_unref(tags);
    return NULL;
  }

  memset(params, 0, sizeof(params));
  memset(result, 0, sizeof(result));
  memset(category, 0, sizeof(category));
  memset(value, 0, sizeof(value));

  if (mysql_stmt_prepare(stmt,
                         "SELECT tags.id, tags.category, tags.value "
                         "FROM tags JOIN stamp_tags ON stamp_tags.tag_id = tags.id "
                         "WHERE stamp_tags.stamp_id = ? ORDER BY tags.category ASC, tags.value ASC",
                         (unsigned long) strlen("SELECT tags.id, tags.category, tags.value "
                                                "FROM tags JOIN stamp_tags ON stamp_tags.tag_id = tags.id "
                                                "WHERE stamp_tags.stamp_id = ? ORDER BY tags.category ASC, tags.value ASC")) != 0) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to prepare mariadb tag list for stamp: %s",
                mysql_stmt_error(stmt));
    mysql_stmt_close(stmt);
    g_ptr_array_unref(tags);
    return NULL;
  }

  params[0].buffer_type = MYSQL_TYPE_LONGLONG;
  params[0].buffer = &stamp_value;
  params[0].is_unsigned = 1;
  if (mysql_stmt_bind_param(stmt, params) != 0 || mysql_stmt_execute(stmt) != 0) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to query mariadb tags for stamp: %s",
                mysql_stmt_error(stmt));
    mysql_stmt_close(stmt);
    g_ptr_array_unref(tags);
    return NULL;
  }

  result[0].buffer_type = MYSQL_TYPE_LONGLONG;
  result[0].buffer = &tag_id;
  result[0].is_unsigned = 1;
  result[1].buffer_type = MYSQL_TYPE_STRING;
  result[1].buffer = category;
  result[1].buffer_length = sizeof(category);
  result[1].length = &category_length;
  result[2].buffer_type = MYSQL_TYPE_STRING;
  result[2].buffer = value;
  result[2].buffer_length = sizeof(value);
  result[2].length = &value_length;

  if (mysql_stmt_bind_result(stmt, result) != 0) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to bind mariadb tags for stamp result: %s",
                mysql_stmt_error(stmt));
    mysql_stmt_close(stmt);
    g_ptr_array_unref(tags);
    return NULL;
  }

  while ((fetch_rc = mysql_stmt_fetch(stmt)) == 0 || fetch_rc == MYSQL_DATA_TRUNCATED) {
    category[MIN(category_length, sizeof(category) - 1)] = '\0';
    value[MIN(value_length, sizeof(value) - 1)] = '\0';
    g_ptr_array_add(tags, tag_new((gint64) tag_id, category, value));
  }

  if (fetch_rc != MYSQL_NO_DATA) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to fetch mariadb tags for stamp: %s",
                mysql_stmt_error(stmt));
    mysql_stmt_close(stmt);
    g_ptr_array_unref(tags);
    return NULL;
  }

  mysql_stmt_close(stmt);
  return tags;
}

static GPtrArray *
mariadb_list_all_tags(PhilatelistDb *db,
                      GError **error)
{
  MYSQL_STMT *stmt = mysql_stmt_init(db->handle.mariadb);
  MYSQL_BIND result[3];
  my_ulonglong tag_id = 0;
  gchar category[129];
  gchar value[256];
  unsigned long category_length = 0;
  unsigned long value_length = 0;
  int fetch_rc = 0;
  GPtrArray *tags = g_ptr_array_new_with_free_func((GDestroyNotify) philatelist_tag_free);

  if (stmt == NULL) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to initialize mariadb tag list");
    g_ptr_array_unref(tags);
    return NULL;
  }

  memset(result, 0, sizeof(result));
  memset(category, 0, sizeof(category));
  memset(value, 0, sizeof(value));

  if (mysql_stmt_prepare(stmt,
                         "SELECT id, category, value FROM tags ORDER BY category ASC, value ASC",
                         (unsigned long) strlen("SELECT id, category, value FROM tags ORDER BY category ASC, value ASC")) != 0 ||
      mysql_stmt_execute(stmt) != 0) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to query mariadb tags: %s",
                mysql_stmt_error(stmt));
    mysql_stmt_close(stmt);
    g_ptr_array_unref(tags);
    return NULL;
  }

  result[0].buffer_type = MYSQL_TYPE_LONGLONG;
  result[0].buffer = &tag_id;
  result[0].is_unsigned = 1;
  result[1].buffer_type = MYSQL_TYPE_STRING;
  result[1].buffer = category;
  result[1].buffer_length = sizeof(category);
  result[1].length = &category_length;
  result[2].buffer_type = MYSQL_TYPE_STRING;
  result[2].buffer = value;
  result[2].buffer_length = sizeof(value);
  result[2].length = &value_length;

  if (mysql_stmt_bind_result(stmt, result) != 0) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to bind mariadb tag list result: %s",
                mysql_stmt_error(stmt));
    mysql_stmt_close(stmt);
    g_ptr_array_unref(tags);
    return NULL;
  }

  while ((fetch_rc = mysql_stmt_fetch(stmt)) == 0 || fetch_rc == MYSQL_DATA_TRUNCATED) {
    category[MIN(category_length, sizeof(category) - 1)] = '\0';
    value[MIN(value_length, sizeof(value) - 1)] = '\0';
    g_ptr_array_add(tags, tag_new((gint64) tag_id, category, value));
  }

  if (fetch_rc != MYSQL_NO_DATA) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to fetch mariadb tags: %s",
                mysql_stmt_error(stmt));
    mysql_stmt_close(stmt);
    g_ptr_array_unref(tags);
    return NULL;
  }

  mysql_stmt_close(stmt);
  return tags;
}

static gboolean
mariadb_find_tag(PhilatelistDb *db,
                 const gchar *category,
                 const gchar *value,
                 PhilatelistTag **tag,
                 GError **error)
{
  gint64 tag_id = 0;

  *tag = NULL;

  if (!mariadb_find_tag_id(db, category, value, &tag_id, error)) {
    return FALSE;
  }

  if (tag_id != 0) {
    *tag = tag_new(tag_id, category, value);
  }

  return TRUE;
}

static GPtrArray *
mariadb_list_public_stamps_by_tag(PhilatelistDb *db,
                                  const gchar *category,
                                  const gchar *value,
                                  GError **error)
{
  MYSQL_STMT *stmt = mysql_stmt_init(db->handle.mariadb);
  MYSQL_BIND params[2];
  MYSQL_BIND result[5];
  unsigned long category_length = (unsigned long) strlen(category);
  unsigned long value_length = (unsigned long) strlen(value);
  my_ulonglong stamp_id = 0;
  my_ulonglong collection_id = 0;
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
                "failed to initialize mariadb public stamps by tag");
    g_ptr_array_unref(stamps);
    return NULL;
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
                         "JOIN stamp_tags ON stamp_tags.stamp_id = stamps.id "
                         "JOIN tags ON tags.id = stamp_tags.tag_id "
                         "WHERE collections.is_public = 1 AND tags.category = ? AND tags.value = ? "
                         "ORDER BY stamps.id ASC",
                         (unsigned long) strlen("SELECT stamps.id, stamps.collection_id, stamps.title, stamps.description, stamps.image_path "
                                                "FROM stamps "
                                                "JOIN collections ON collections.id = stamps.collection_id "
                                                "JOIN stamp_tags ON stamp_tags.stamp_id = stamps.id "
                                                "JOIN tags ON tags.id = stamp_tags.tag_id "
                                                "WHERE collections.is_public = 1 AND tags.category = ? AND tags.value = ? "
                                                "ORDER BY stamps.id ASC")) != 0) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to prepare mariadb public stamps by tag: %s",
                mysql_stmt_error(stmt));
    mysql_stmt_close(stmt);
    g_ptr_array_unref(stamps);
    return NULL;
  }

  params[0].buffer_type = MYSQL_TYPE_STRING;
  params[0].buffer = (char *) category;
  params[0].buffer_length = category_length;
  params[0].length = &category_length;
  params[1].buffer_type = MYSQL_TYPE_STRING;
  params[1].buffer = (char *) value;
  params[1].buffer_length = value_length;
  params[1].length = &value_length;
  if (mysql_stmt_bind_param(stmt, params) != 0 || mysql_stmt_execute(stmt) != 0) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to query mariadb public stamps by tag: %s",
                mysql_stmt_error(stmt));
    mysql_stmt_close(stmt);
    g_ptr_array_unref(stamps);
    return NULL;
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
                "failed to bind mariadb public stamps by tag result: %s",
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
                              (gint64) collection_id,
                              title,
                              description,
                              image_path));
  }

  if (fetch_rc != MYSQL_NO_DATA) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_QUERY_FAILED,
                "failed to fetch mariadb public stamps by tag: %s",
                mysql_stmt_error(stmt));
    mysql_stmt_close(stmt);
    g_ptr_array_unref(stamps);
    return NULL;
  }

  mysql_stmt_close(stmt);
  return stamps;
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
  PhilatelistDb *db = NULL;
  gboolean exists = FALSE;
  gboolean ok = FALSE;
  gint64 resolved_tag_id = 0;

  if (tag_id != NULL) {
    *tag_id = 0;
  }

  if (!normalize_tag_input(category, value, &normalized, error)) {
    return FALSE;
  }

  db = philatelist_db_open(config, error);
  if (db == NULL) {
    normalized_tag_input_clear(&normalized);
    return FALSE;
  }

  if (db->backend == PHILATELIST_DB_BACKEND_SQLITE) {
    ok = sqlite_stamp_exists(db, stamp_id, &exists, error) &&
         exists &&
         sqlite_create_tag_if_missing(db, normalized.category, normalized.value, &resolved_tag_id, error) &&
         sqlite_attach_tag_to_stamp(db, stamp_id, resolved_tag_id, error);
  } else {
    ok = mariadb_stamp_exists(db, stamp_id, &exists, error) &&
         exists &&
         mariadb_create_tag_if_missing(db, normalized.category, normalized.value, &resolved_tag_id, error) &&
         mariadb_attach_tag_to_stamp(db, stamp_id, resolved_tag_id, error);
  }

  if (!exists && ok == FALSE && error != NULL && *error == NULL) {
    g_set_error(error,
                PHILATELIST_TAG_ERROR,
                PHILATELIST_TAG_ERROR_STAMP_NOT_FOUND,
                "stamp does not exist");
  } else if (!exists) {
    g_set_error(error,
                PHILATELIST_TAG_ERROR,
                PHILATELIST_TAG_ERROR_STAMP_NOT_FOUND,
                "stamp does not exist");
  }

  if (ok && tag_id != NULL) {
    *tag_id = resolved_tag_id;
  }

  philatelist_db_close(db);
  normalized_tag_input_clear(&normalized);
  return ok;
}

GPtrArray *
philatelist_tag_list_for_stamp(const PhilatelistConfig *config,
                               gint64 stamp_id,
                               GError **error)
{
  PhilatelistDb *db = philatelist_db_open(config, error);
  GPtrArray *tags = NULL;

  if (db == NULL) {
    return NULL;
  }

  if (db->backend == PHILATELIST_DB_BACKEND_SQLITE) {
    tags = sqlite_list_tags_for_stamp(db, stamp_id, error);
  } else {
    tags = mariadb_list_tags_for_stamp(db, stamp_id, error);
  }

  philatelist_db_close(db);
  return tags;
}

GPtrArray *
philatelist_tag_list_all(const PhilatelistConfig *config,
                         GError **error)
{
  PhilatelistDb *db = philatelist_db_open(config, error);
  GPtrArray *tags = NULL;

  if (db == NULL) {
    return NULL;
  }

  if (db->backend == PHILATELIST_DB_BACKEND_SQLITE) {
    tags = sqlite_list_all_tags(db, error);
  } else {
    tags = mariadb_list_all_tags(db, error);
  }

  philatelist_db_close(db);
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
  PhilatelistDb *db = NULL;
  gboolean ok = FALSE;

  g_return_val_if_fail(tag != NULL, FALSE);
  *tag = NULL;

  if (!normalize_tag_input(category, value, &normalized, error)) {
    return FALSE;
  }

  db = philatelist_db_open(config, error);
  if (db == NULL) {
    normalized_tag_input_clear(&normalized);
    return FALSE;
  }

  if (db->backend == PHILATELIST_DB_BACKEND_SQLITE) {
    ok = sqlite_find_tag(db, normalized.category, normalized.value, tag, error);
  } else {
    ok = mariadb_find_tag(db, normalized.category, normalized.value, tag, error);
  }

  philatelist_db_close(db);
  normalized_tag_input_clear(&normalized);
  return ok;
}

GPtrArray *
philatelist_tag_list_public_stamps(const PhilatelistConfig *config,
                                   const gchar *category,
                                   const gchar *value,
                                   GError **error)
{
  NormalizedTagInput normalized;
  PhilatelistDb *db = NULL;
  GPtrArray *stamps = NULL;

  if (!normalize_tag_input(category, value, &normalized, error)) {
    return NULL;
  }

  db = philatelist_db_open(config, error);
  if (db == NULL) {
    normalized_tag_input_clear(&normalized);
    return NULL;
  }

  if (db->backend == PHILATELIST_DB_BACKEND_SQLITE) {
    stamps = sqlite_list_public_stamps_by_tag(db, normalized.category, normalized.value, error);
  } else {
    stamps = mariadb_list_public_stamps_by_tag(db, normalized.category, normalized.value, error);
  }

  philatelist_db_close(db);
  normalized_tag_input_clear(&normalized);
  return stamps;
}
