#include "philatelist/collection.h"

#include "philatelist/input.h"
#include "philatelist/orm.h"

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

static GPtrArray *
collection_list_from_model(GdaDataModel *model,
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

static PhilatelistCollectionRevision *
collection_revision_from_model_row(GdaDataModel *model,
                                   gint row,
                                   GError **error)
{
  const GValue *id_value = NULL;
  const GValue *collection_id_value = NULL;
  const GValue *slug_value = NULL;
  const GValue *title_value = NULL;
  const GValue *description_value = NULL;
  const GValue *public_value = NULL;
  const GValue *action_value = NULL;
  const GValue *recorded_at_value = NULL;
  PhilatelistCollectionRevision *revision = NULL;

  id_value = gda_data_model_get_value_at(model, 0, row, error);
  collection_id_value = gda_data_model_get_value_at(model, 1, row, error);
  slug_value = gda_data_model_get_value_at(model, 2, row, error);
  title_value = gda_data_model_get_value_at(model, 3, row, error);
  description_value = gda_data_model_get_value_at(model, 4, row, error);
  public_value = gda_data_model_get_value_at(model, 5, row, error);
  action_value = gda_data_model_get_value_at(model, 6, row, error);
  recorded_at_value = gda_data_model_get_value_at(model, 7, row, error);
  if (id_value == NULL || collection_id_value == NULL || slug_value == NULL ||
      title_value == NULL || description_value == NULL || public_value == NULL ||
      action_value == NULL || recorded_at_value == NULL) {
    return NULL;
  }

  revision = g_new0(PhilatelistCollectionRevision, 1);
  revision->id = philatelist_orm_value_as_int64(id_value);
  revision->collection_id = philatelist_orm_value_as_int64(collection_id_value);
  revision->slug = philatelist_orm_value_dup_string(slug_value);
  revision->title = philatelist_orm_value_dup_string(title_value);
  revision->description = philatelist_orm_value_dup_string(description_value);
  revision->is_public = philatelist_orm_value_as_int64(public_value) != 0;
  revision->revision_action = philatelist_orm_value_dup_string(action_value);
  revision->recorded_at = philatelist_orm_value_dup_string(recorded_at_value);
  return revision;
}

static GPtrArray *
collection_revision_list_from_model(GdaDataModel *model,
                                    GError **error)
{
  GPtrArray *revisions = g_ptr_array_new_with_free_func((GDestroyNotify) philatelist_collection_revision_free);

  for (gint row = 0; row < gda_data_model_get_n_rows(model); row++) {
    PhilatelistCollectionRevision *revision = collection_revision_from_model_row(model, row, error);
    if (revision == NULL) {
      g_ptr_array_unref(revisions);
      return NULL;
    }
    g_ptr_array_add(revisions, revision);
  }

  return revisions;
}

static gboolean
record_collection_revision_with_orm(PhilatelistOrm *orm,
                                    const PhilatelistCollection *collection,
                                    const gchar *revision_action,
                                    GError **error)
{
  GdaStatement *stmt = NULL;
  GdaSet *params = NULL;
  gint changed = -1;

  stmt = philatelist_orm_parse_statement(orm,
                                         "INSERT INTO collection_revisions(collection_id, slug, title, description, is_public, revision_action, recorded_at) "
                                         "VALUES (##collection_id::gint64, ##slug::gchararray, ##title::gchararray, "
                                         "##description::gchararray, ##is_public::gint, ##revision_action::gchararray, CURRENT_TIMESTAMP)",
                                         &params,
                                         error);
  if (stmt != NULL &&
      gda_set_set_holder_value(params, error, "collection_id", collection != NULL ? collection->id : 0, NULL) &&
      gda_set_set_holder_value(params, error, "slug", collection != NULL ? collection->slug : "", NULL) &&
      gda_set_set_holder_value(params, error, "title", collection != NULL ? collection->title : "", NULL) &&
      gda_set_set_holder_value(params, error, "description", collection != NULL ? collection->description : "", NULL) &&
      gda_set_set_holder_value(params, error, "is_public", collection != NULL && collection->is_public ? 1 : 0, NULL) &&
      gda_set_set_holder_value(params, error, "revision_action", revision_action != NULL ? revision_action : "update", NULL)) {
    changed = philatelist_orm_statement_execute_non_select(orm, stmt, params, error);
  }

  if (params != NULL) {
    g_object_unref(params);
  }
  if (stmt != NULL) {
    g_object_unref(stmt);
  }

  return philatelist_orm_non_select_succeeded(changed);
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

void
philatelist_collection_revision_free(PhilatelistCollectionRevision *revision)
{
  if (revision == NULL) {
    return;
  }

  g_free(revision->slug);
  g_free(revision->title);
  g_free(revision->description);
  g_free(revision->revision_action);
  g_free(revision->recorded_at);
  g_free(revision);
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
  PhilatelistOrm *orm = NULL;
  GdaStatement *stmt = NULL;
  GdaSet *params = NULL;
  PhilatelistCollection *existing = NULL;
  gint changed = 0;
  gboolean ok = FALSE;

  if (collection_id != NULL) {
    *collection_id = 0;
  }

  if (!normalize_collection_input(slug, title, description, &input, error)) {
    return FALSE;
  }

  orm = philatelist_orm_open(config, error);
  if (orm == NULL) {
    normalized_collection_input_clear(&input);
    return FALSE;
  }

  if (!philatelist_collection_get_by_slug(config, input.slug, &existing, error)) {
    philatelist_orm_close(orm);
    normalized_collection_input_clear(&input);
    return FALSE;
  }
  if (existing != NULL) {
    philatelist_collection_free(existing);
    g_set_error(error,
                PHILATELIST_COLLECTION_ERROR,
                PHILATELIST_COLLECTION_ERROR_ALREADY_EXISTS,
                "collection slug already exists: %s",
                input.slug);
    philatelist_orm_close(orm);
    normalized_collection_input_clear(&input);
    return FALSE;
  }

  stmt = philatelist_orm_parse_statement(orm,
                                         "INSERT INTO collections(slug, title, description, is_public) "
                                         "VALUES (##slug::gchararray, ##title::gchararray, ##description::gchararray, ##is_public::gint)",
                                         &params,
                                         error);
  if (stmt != NULL &&
      gda_set_set_holder_value(params, error, "slug", input.slug, NULL) &&
      gda_set_set_holder_value(params, error, "title", input.title, NULL) &&
      gda_set_set_holder_value(params, error, "description", input.description, NULL) &&
      gda_set_set_holder_value(params, error, "is_public", is_public ? 1 : 0, NULL)) {
    changed = philatelist_orm_statement_execute_non_select(orm, stmt, params, error);
  }

  if (params != NULL) {
    g_object_unref(params);
  }
  if (stmt != NULL) {
    g_object_unref(stmt);
  }

  if (changed == 1) {
    PhilatelistCollection *created = NULL;
    if (philatelist_collection_get_by_slug(config, input.slug, &created, error) && created != NULL) {
      PhilatelistOrm *record_orm = philatelist_orm_open(config, error);
      if (record_orm != NULL) {
        if (!record_collection_revision_with_orm(record_orm, created, "create", error)) {
          philatelist_orm_close(record_orm);
          philatelist_collection_free(created);
          philatelist_orm_close(orm);
          normalized_collection_input_clear(&input);
          return FALSE;
        }
        philatelist_orm_close(record_orm);
      } else {
        philatelist_collection_free(created);
        philatelist_orm_close(orm);
        normalized_collection_input_clear(&input);
        return FALSE;
      }
      if (collection_id != NULL) {
        *collection_id = created->id;
      }
      philatelist_collection_free(created);
      ok = TRUE;
    }
  }

  philatelist_orm_close(orm);
  normalized_collection_input_clear(&input);
  return ok;
}

gboolean
philatelist_collection_update(const PhilatelistConfig *config,
                              const gchar *current_slug,
                              const gchar *new_slug,
                              const gchar *title,
                              const gchar *description,
                              gboolean is_public,
                              gboolean *updated,
                              GError **error)
{
  NormalizedCollectionInput input;
  PhilatelistCollection *existing = NULL;
  PhilatelistCollection *conflict = NULL;
  PhilatelistOrm *orm = NULL;
  GdaStatement *stmt = NULL;
  GdaSet *params = NULL;
  gint changed = -1;
  gchar *updated_slug = NULL;

  g_return_val_if_fail(updated != NULL, FALSE);
  *updated = FALSE;

  if (!normalize_collection_input(new_slug, title, description, &input, error)) {
    return FALSE;
  }

  if (!philatelist_collection_get_by_slug(config, current_slug, &existing, error)) {
    normalized_collection_input_clear(&input);
    return FALSE;
  }
  if (existing == NULL) {
    normalized_collection_input_clear(&input);
    return TRUE;
  }

  /* 修改 slug 时要先做唯一性检查，避免把“更新自己”误判成冲突。 */
  if (g_strcmp0(existing->slug, input.slug) != 0) {
    if (!philatelist_collection_get_by_slug(config, input.slug, &conflict, error)) {
      philatelist_collection_free(existing);
      normalized_collection_input_clear(&input);
      return FALSE;
    }
    if (conflict != NULL) {
      philatelist_collection_free(conflict);
      philatelist_collection_free(existing);
      normalized_collection_input_clear(&input);
      g_set_error(error,
                  PHILATELIST_COLLECTION_ERROR,
                  PHILATELIST_COLLECTION_ERROR_ALREADY_EXISTS,
                  "collection slug already exists: %s",
                  input.slug);
      return FALSE;
    }
  }

  orm = philatelist_orm_open(config, error);
  if (orm == NULL) {
    philatelist_collection_free(existing);
    normalized_collection_input_clear(&input);
    return FALSE;
  }

  stmt = philatelist_orm_parse_statement(orm,
                                         "UPDATE collections "
                                         "SET slug = ##slug::gchararray, "
                                         "title = ##title::gchararray, "
                                         "description = ##description::gchararray, "
                                         "is_public = ##is_public::gint "
                                         "WHERE id = ##id::gint64",
                                         &params,
                                         error);
  if (stmt != NULL &&
      gda_set_set_holder_value(params, error, "slug", input.slug, NULL) &&
      gda_set_set_holder_value(params, error, "title", input.title, NULL) &&
      gda_set_set_holder_value(params, error, "description", input.description, NULL) &&
      gda_set_set_holder_value(params, error, "is_public", is_public ? 1 : 0, NULL) &&
      gda_set_set_holder_value(params, error, "id", existing->id, NULL)) {
    changed = philatelist_orm_statement_execute_non_select(orm, stmt, params, error);
  }

  if (params != NULL) {
    g_object_unref(params);
  }
  if (stmt != NULL) {
    g_object_unref(stmt);
  }
  updated_slug = g_strdup(input.slug);
  philatelist_orm_close(orm);
  philatelist_collection_free(existing);
  normalized_collection_input_clear(&input);

  if (!philatelist_orm_non_select_succeeded(changed)) {
    return FALSE;
  }

  *updated = changed > 0;
  if (*updated) {
    PhilatelistCollection *reloaded = NULL;
    PhilatelistOrm *record_orm = NULL;

    if (!philatelist_collection_get_by_slug(config, updated_slug, &reloaded, error)) {
      g_free(updated_slug);
      return FALSE;
    }
    if (reloaded == NULL) {
      g_free(updated_slug);
      return FALSE;
    }

    record_orm = philatelist_orm_open(config, error);
    if (record_orm == NULL ||
        !record_collection_revision_with_orm(record_orm, reloaded, "update", error)) {
      if (record_orm != NULL) {
        philatelist_orm_close(record_orm);
      }
      philatelist_collection_free(reloaded);
      g_free(updated_slug);
      return FALSE;
    }

    philatelist_orm_close(record_orm);
    philatelist_collection_free(reloaded);
  }

  g_free(updated_slug);
  return TRUE;
}

gboolean
philatelist_collection_delete(const PhilatelistConfig *config,
                              const gchar *slug,
                              gboolean *deleted,
                              GError **error)
{
  PhilatelistCollection *existing = NULL;
  PhilatelistOrm *orm = NULL;
  gboolean ok = FALSE;
  const gchar *sql_delete_stamp_tags =
    "DELETE FROM stamp_tags WHERE stamp_id IN (SELECT id FROM stamps WHERE collection_id = ##collection_id::gint64)";
  const gchar *sql_delete_stamps =
    "DELETE FROM stamps WHERE collection_id = ##collection_id::gint64";
  const gchar *sql_delete_orphan_tags =
    "DELETE FROM tags WHERE id NOT IN (SELECT DISTINCT tag_id FROM stamp_tags)";
  const gchar *sql_delete_collection =
    "DELETE FROM collections WHERE id = ##collection_id::gint64";
  const gchar *queries_with_collection_id[] = {
    sql_delete_stamp_tags,
    sql_delete_stamps,
    sql_delete_collection
  };

  g_return_val_if_fail(deleted != NULL, FALSE);
  *deleted = FALSE;

  if (!philatelist_collection_get_by_slug(config, slug, &existing, error)) {
    return FALSE;
  }
  if (existing == NULL) {
    return TRUE;
  }

  orm = philatelist_orm_open(config, error);
  if (orm == NULL) {
    philatelist_collection_free(existing);
    return FALSE;
  }

  if (!philatelist_orm_begin(orm, error)) {
    philatelist_orm_close(orm);
    philatelist_collection_free(existing);
    return FALSE;
  }

  ok = record_collection_revision_with_orm(orm, existing, "delete", error);
  for (guint i = 0; ok && i < G_N_ELEMENTS(queries_with_collection_id); i++) {
    GdaStatement *stmt = NULL;
    GdaSet *params = NULL;

    stmt = philatelist_orm_parse_statement(orm, queries_with_collection_id[i], &params, error);
    if (stmt == NULL ||
        !gda_set_set_holder_value(params, error, "collection_id", existing->id, NULL) ||
        !philatelist_orm_non_select_succeeded(
          philatelist_orm_statement_execute_non_select(orm, stmt, params, error))) {
      ok = FALSE;
    }

    if (params != NULL) {
      g_object_unref(params);
    }
    if (stmt != NULL) {
      g_object_unref(stmt);
    }

    if (!ok) {
      break;
    }
  }

  if (ok) {
    ok = philatelist_orm_non_select_succeeded(
      philatelist_orm_execute_non_select(orm, sql_delete_orphan_tags, error));
  }

  if (ok) {
    ok = philatelist_orm_commit(orm, error);
  } else {
    philatelist_orm_rollback(orm);
  }

  philatelist_orm_close(orm);
  philatelist_collection_free(existing);
  if (!ok) {
    return FALSE;
  }

  *deleted = TRUE;
  return TRUE;
}

GPtrArray *
philatelist_collection_revision_list(const PhilatelistConfig *config,
                                     const gchar *slug,
                                     GError **error)
{
  gchar *normalized_slug = NULL;
  PhilatelistCollection *collection = NULL;
  PhilatelistOrm *orm = NULL;
  GdaStatement *stmt = NULL;
  GdaSet *params = NULL;
  GdaDataModel *model = NULL;
  GPtrArray *revisions = NULL;
  const gchar *sql = NULL;

  if (!philatelist_input_normalize(slug, 128, &normalized_slug, error)) {
    return NULL;
  }

  if (!philatelist_collection_get_by_slug(config, normalized_slug, &collection, error)) {
    g_free(normalized_slug);
    return NULL;
  }

  orm = philatelist_orm_open(config, error);
  if (orm == NULL) {
    philatelist_collection_free(collection);
    g_free(normalized_slug);
    return NULL;
  }

  sql = collection != NULL
    ? "SELECT id, collection_id, slug, title, description, is_public, revision_action, recorded_at "
      "FROM collection_revisions WHERE collection_id = ##collection_id::gint64 ORDER BY id DESC"
    : "SELECT id, collection_id, slug, title, description, is_public, revision_action, recorded_at "
      "FROM collection_revisions WHERE slug = ##slug::gchararray ORDER BY id DESC";

  stmt = philatelist_orm_parse_statement(orm, sql, &params, error);
  if (stmt != NULL) {
    if (collection != NULL) {
      gda_set_set_holder_value(params, error, "collection_id", collection->id, NULL);
    } else {
      gda_set_set_holder_value(params, error, "slug", normalized_slug, NULL);
    }
    if (error == NULL || *error == NULL) {
      model = philatelist_orm_statement_execute_select(orm, stmt, params, error);
    }
  }

  if (model != NULL) {
    revisions = collection_revision_list_from_model(model, error);
    g_object_unref(model);
  }

  if (params != NULL) {
    g_object_unref(params);
  }
  if (stmt != NULL) {
    g_object_unref(stmt);
  }
  philatelist_orm_close(orm);
  philatelist_collection_free(collection);
  g_free(normalized_slug);
  return revisions;
}

gboolean
philatelist_collection_restore_revision(const PhilatelistConfig *config,
                                        gint64 revision_id,
                                        gboolean *restored,
                                        GError **error)
{
  PhilatelistOrm *orm = NULL;
  GdaStatement *stmt = NULL;
  GdaSet *params = NULL;
  GdaDataModel *model = NULL;
  PhilatelistCollectionRevision *revision = NULL;
  PhilatelistCollection *current = NULL;
  PhilatelistCollection *slug_conflict = NULL;
  gboolean ok = FALSE;

  g_return_val_if_fail(restored != NULL, FALSE);
  *restored = FALSE;

  orm = philatelist_orm_open(config, error);
  if (orm == NULL) {
    return FALSE;
  }

  stmt = philatelist_orm_parse_statement(orm,
                                         "SELECT id, collection_id, slug, title, description, is_public, revision_action, recorded_at "
                                         "FROM collection_revisions WHERE id = ##revision_id::gint64 LIMIT 1",
                                         &params,
                                         error);
  if (stmt != NULL &&
      gda_set_set_holder_value(params, error, "revision_id", revision_id, NULL)) {
    model = philatelist_orm_statement_execute_select(orm, stmt, params, error);
  }
  if (params != NULL) {
    g_object_unref(params);
  }
  if (stmt != NULL) {
    g_object_unref(stmt);
  }

  if (model == NULL) {
    philatelist_orm_close(orm);
    return FALSE;
  }
  if (gda_data_model_get_n_rows(model) > 0) {
    revision = collection_revision_from_model_row(model, 0, error);
  }
  g_object_unref(model);

  if (revision == NULL) {
    philatelist_orm_close(orm);
    return TRUE;
  }

  if (!philatelist_collection_get_by_id(config, revision->collection_id, &current, error)) {
    philatelist_collection_revision_free(revision);
    philatelist_orm_close(orm);
    return FALSE;
  }

  if (current != NULL && g_strcmp0(current->slug, revision->slug) != 0) {
    if (!philatelist_collection_get_by_slug(config, revision->slug, &slug_conflict, error)) {
      philatelist_collection_free(current);
      philatelist_collection_revision_free(revision);
      philatelist_orm_close(orm);
      return FALSE;
    }
    if (slug_conflict != NULL) {
      philatelist_collection_free(slug_conflict);
      philatelist_collection_free(current);
      philatelist_collection_revision_free(revision);
      philatelist_orm_close(orm);
      g_set_error(error,
                  PHILATELIST_COLLECTION_ERROR,
                  PHILATELIST_COLLECTION_ERROR_ALREADY_EXISTS,
                  "collection slug already exists: %s",
                  revision->slug);
      return FALSE;
    }
  }

  if (!philatelist_orm_begin(orm, error)) {
    philatelist_collection_free(current);
    philatelist_collection_revision_free(revision);
    philatelist_orm_close(orm);
    return FALSE;
  }

  if (current != NULL) {
    GdaStatement *update_stmt = NULL;
    GdaSet *update_params = NULL;

    update_stmt = philatelist_orm_parse_statement(orm,
                                                  "UPDATE collections SET slug = ##slug::gchararray, "
                                                  "title = ##title::gchararray, description = ##description::gchararray, "
                                                  "is_public = ##is_public::gint WHERE id = ##id::gint64",
                                                  &update_params,
                                                  error);
    ok = update_stmt != NULL &&
         gda_set_set_holder_value(update_params, error, "slug", revision->slug, NULL) &&
         gda_set_set_holder_value(update_params, error, "title", revision->title, NULL) &&
         gda_set_set_holder_value(update_params, error, "description", revision->description, NULL) &&
         gda_set_set_holder_value(update_params, error, "is_public", revision->is_public ? 1 : 0, NULL) &&
         gda_set_set_holder_value(update_params, error, "id", current->id, NULL) &&
         philatelist_orm_non_select_succeeded(
           philatelist_orm_statement_execute_non_select(orm, update_stmt, update_params, error));
    if (update_params != NULL) {
      g_object_unref(update_params);
    }
    if (update_stmt != NULL) {
      g_object_unref(update_stmt);
    }
  } else {
    GdaStatement *insert_stmt = NULL;
    GdaSet *insert_params = NULL;

    insert_stmt = philatelist_orm_parse_statement(orm,
                                                  "INSERT INTO collections(slug, title, description, is_public) "
                                                  "VALUES (##slug::gchararray, ##title::gchararray, ##description::gchararray, ##is_public::gint)",
                                                  &insert_params,
                                                  error);
    ok = insert_stmt != NULL &&
         gda_set_set_holder_value(insert_params, error, "slug", revision->slug, NULL) &&
         gda_set_set_holder_value(insert_params, error, "title", revision->title, NULL) &&
         gda_set_set_holder_value(insert_params, error, "description", revision->description, NULL) &&
         gda_set_set_holder_value(insert_params, error, "is_public", revision->is_public ? 1 : 0, NULL) &&
         philatelist_orm_non_select_succeeded(
           philatelist_orm_statement_execute_non_select(orm, insert_stmt, insert_params, error));
    if (insert_params != NULL) {
      g_object_unref(insert_params);
    }
    if (insert_stmt != NULL) {
      g_object_unref(insert_stmt);
    }
  }

  if (ok) {
    ok = philatelist_orm_commit(orm, error);
  } else {
    philatelist_orm_rollback(orm);
  }

  philatelist_collection_free(current);
  philatelist_orm_close(orm);
  if (!ok) {
    philatelist_collection_revision_free(revision);
    return FALSE;
  }

  {
    PhilatelistCollection *reloaded = NULL;
    PhilatelistOrm *record_orm = NULL;

    if (!philatelist_collection_get_by_slug(config, revision->slug, &reloaded, error) || reloaded == NULL) {
      philatelist_collection_free(reloaded);
      return FALSE;
    }

    record_orm = philatelist_orm_open(config, error);
    if (record_orm == NULL || !record_collection_revision_with_orm(record_orm, reloaded, "restore", error)) {
      if (record_orm != NULL) {
        philatelist_orm_close(record_orm);
      }
      philatelist_collection_free(reloaded);
      return FALSE;
    }

    philatelist_orm_close(record_orm);
    philatelist_collection_free(reloaded);
  }

  philatelist_collection_revision_free(revision);
  *restored = TRUE;
  return TRUE;
}

GPtrArray *
philatelist_collection_list_public(const PhilatelistConfig *config,
                                   GError **error)
{
  PhilatelistOrm *orm = philatelist_orm_open(config, error);
  GdaDataModel *model = NULL;
  GPtrArray *collections = NULL;

  if (orm == NULL) {
    return NULL;
  }

  model = philatelist_orm_execute_select(orm,
                                         "SELECT id, slug, title, description, is_public "
                                         "FROM collections WHERE is_public = 1 ORDER BY id ASC",
                                         error);
  if (model != NULL) {
    collections = collection_list_from_model(model, error);
    g_object_unref(model);
  }

  philatelist_orm_close(orm);
  return collections;
}

GPtrArray *
philatelist_collection_list_all(const PhilatelistConfig *config,
                                GError **error)
{
  PhilatelistOrm *orm = philatelist_orm_open(config, error);
  GdaDataModel *model = NULL;
  GPtrArray *collections = NULL;

  if (orm == NULL) {
    return NULL;
  }

  model = philatelist_orm_execute_select(orm,
                                         "SELECT id, slug, title, description, is_public FROM collections ORDER BY id ASC",
                                         error);
  if (model != NULL) {
    collections = collection_list_from_model(model, error);
    g_object_unref(model);
  }

  philatelist_orm_close(orm);
  return collections;
}

gboolean
philatelist_collection_get_public_by_slug(const PhilatelistConfig *config,
                                          const gchar *slug,
                                          PhilatelistCollection **collection,
                                          GError **error)
{
  gchar *normalized_slug = NULL;
  PhilatelistOrm *orm = NULL;
  GdaStatement *stmt = NULL;
  GdaSet *params = NULL;
  GdaDataModel *model = NULL;

  g_return_val_if_fail(collection != NULL, FALSE);
  *collection = NULL;

  if (!philatelist_input_normalize(slug, 128, &normalized_slug, error)) {
    return FALSE;
  }

  orm = philatelist_orm_open(config, error);
  if (orm == NULL) {
    g_free(normalized_slug);
    return FALSE;
  }

  stmt = philatelist_orm_parse_statement(orm,
                                         "SELECT id, slug, title, description, is_public "
                                         "FROM collections WHERE slug = ##slug::gchararray AND is_public = 1 LIMIT 1",
                                         &params,
                                         error);
  if (stmt != NULL &&
      gda_set_set_holder_value(params, error, "slug", normalized_slug, NULL)) {
    model = philatelist_orm_statement_execute_select(orm, stmt, params, error);
  }

  if (model != NULL && gda_data_model_get_n_rows(model) > 0) {
    *collection = collection_from_model_row(model, 0, error);
    g_object_unref(model);
  } else if (model != NULL) {
    g_object_unref(model);
  }

  if (params != NULL) {
    g_object_unref(params);
  }
  if (stmt != NULL) {
    g_object_unref(stmt);
  }
  philatelist_orm_close(orm);
  g_free(normalized_slug);
  return error == NULL || *error == NULL;
}

gboolean
philatelist_collection_get_by_slug(const PhilatelistConfig *config,
                                   const gchar *slug,
                                   PhilatelistCollection **collection,
                                   GError **error)
{
  gchar *normalized_slug = NULL;
  PhilatelistOrm *orm = NULL;
  GdaStatement *stmt = NULL;
  GdaSet *params = NULL;
  GdaDataModel *model = NULL;

  g_return_val_if_fail(collection != NULL, FALSE);
  *collection = NULL;

  if (!philatelist_input_normalize(slug, 128, &normalized_slug, error)) {
    return FALSE;
  }

  orm = philatelist_orm_open(config, error);
  if (orm == NULL) {
    g_free(normalized_slug);
    return FALSE;
  }

  stmt = philatelist_orm_parse_statement(orm,
                                         "SELECT id, slug, title, description, is_public "
                                         "FROM collections WHERE slug = ##slug::gchararray LIMIT 1",
                                         &params,
                                         error);
  if (stmt != NULL &&
      gda_set_set_holder_value(params, error, "slug", normalized_slug, NULL)) {
    model = philatelist_orm_statement_execute_select(orm, stmt, params, error);
  }

  if (model != NULL && gda_data_model_get_n_rows(model) > 0) {
    *collection = collection_from_model_row(model, 0, error);
    g_object_unref(model);
  } else if (model != NULL) {
    g_object_unref(model);
  }

  if (params != NULL) {
    g_object_unref(params);
  }
  if (stmt != NULL) {
    g_object_unref(stmt);
  }
  philatelist_orm_close(orm);
  g_free(normalized_slug);
  return error == NULL || *error == NULL;
}

gboolean
philatelist_collection_get_by_id(const PhilatelistConfig *config,
                                 gint64 collection_id,
                                 PhilatelistCollection **collection,
                                 GError **error)
{
  PhilatelistOrm *orm = philatelist_orm_open(config, error);
  GdaStatement *stmt = NULL;
  GdaSet *params = NULL;
  GdaDataModel *model = NULL;

  g_return_val_if_fail(collection != NULL, FALSE);
  *collection = NULL;

  if (orm == NULL) {
    return FALSE;
  }

  stmt = philatelist_orm_parse_statement(orm,
                                         "SELECT id, slug, title, description, is_public "
                                         "FROM collections WHERE id = ##id::gint64 LIMIT 1",
                                         &params,
                                         error);
  if (stmt != NULL &&
      gda_set_set_holder_value(params, error, "id", collection_id, NULL)) {
    model = philatelist_orm_statement_execute_select(orm, stmt, params, error);
  }

  if (model != NULL && gda_data_model_get_n_rows(model) > 0) {
    *collection = collection_from_model_row(model, 0, error);
    g_object_unref(model);
  } else if (model != NULL) {
    g_object_unref(model);
  }

  if (params != NULL) {
    g_object_unref(params);
  }
  if (stmt != NULL) {
    g_object_unref(stmt);
  }
  philatelist_orm_close(orm);
  return error == NULL || *error == NULL;
}
