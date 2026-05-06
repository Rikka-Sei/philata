#include "philatelist/collection.h"

#include "collection_repo.h"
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
        if (!philatelist_collection_repo_record_revision(record_orm, created, "create", error)) {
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
        !philatelist_collection_repo_record_revision(record_orm, reloaded, "update", error)) {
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

  ok = philatelist_collection_repo_record_revision(orm, existing, "delete", error);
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
                                     const gchar *slug, GError **error)
{
  gchar *normalized_slug = NULL;
  PhilatelistOrm *orm = NULL;
  GPtrArray *revisions = NULL;

  if (!philatelist_input_normalize(slug, 128, &normalized_slug, error))
    return NULL;

  orm = philatelist_orm_open(config, error);
  if (orm == NULL) { g_free(normalized_slug); return NULL; }

  revisions = philatelist_collection_repo_revision_list(orm, normalized_slug, error);
  philatelist_orm_close(orm);
  g_free(normalized_slug);
  return revisions;
}

gboolean
philatelist_collection_restore_revision(const PhilatelistConfig *config,
                                        gint64 revision_id, gboolean *restored, GError **error)
{
  PhilatelistOrm *orm = NULL;
  PhilatelistCollectionRevision *revision = NULL;
  PhilatelistCollection *current = NULL;
  PhilatelistCollection *slug_conflict = NULL;
  gboolean ok = FALSE;

  g_return_val_if_fail(restored != NULL, FALSE);
  *restored = FALSE;

  orm = philatelist_orm_open(config, error);
  if (orm == NULL) return FALSE;

  if (!philatelist_collection_repo_get_revision_by_id(orm, revision_id, &revision, error) || revision == NULL) {
    philatelist_orm_close(orm);
    return error == NULL || *error == NULL;
  }

  if (!philatelist_collection_get_by_id(config, revision->collection_id, &current, error)) {
    philatelist_collection_revision_free(revision);
    philatelist_orm_close(orm);
    return FALSE;
  }

  if (current != NULL && g_strcmp0(current->slug, revision->slug) != 0) {
    if (!philatelist_collection_get_by_slug(config, revision->slug, &slug_conflict, error)) {
      philatelist_collection_free(current); philatelist_collection_revision_free(revision);
      philatelist_orm_close(orm); return FALSE;
    }
    if (slug_conflict != NULL) {
      philatelist_collection_free(slug_conflict); philatelist_collection_free(current);
      philatelist_collection_revision_free(revision); philatelist_orm_close(orm);
      g_set_error(error, PHILATELIST_COLLECTION_ERROR, PHILATELIST_COLLECTION_ERROR_ALREADY_EXISTS,
                  "collection slug already exists: %s", revision->slug);
      return FALSE;
    }
  }

  if (!philatelist_orm_begin(orm, error)) {
    philatelist_collection_free(current); philatelist_collection_revision_free(revision);
    philatelist_orm_close(orm); return FALSE;
  }

  if (current != NULL) {
    ok = philatelist_orm_non_select_succeeded(
      philatelist_collection_repo_update(orm, current->id, revision->slug, revision->title,
                                         revision->description, revision->is_public, error));
  } else {
    ok = philatelist_collection_repo_create(orm, revision->slug, revision->title,
                                            revision->description, revision->is_public, NULL, error);
  }

  if (ok) ok = philatelist_orm_commit(orm, error);
  else philatelist_orm_rollback(orm);

  philatelist_collection_free(current); philatelist_orm_close(orm);
  if (!ok) { philatelist_collection_revision_free(revision); return FALSE; }

  {
    PhilatelistCollection *reloaded = NULL; PhilatelistOrm *record_orm = NULL;
    if (!philatelist_collection_get_by_slug(config, revision->slug, &reloaded, error) || reloaded == NULL) {
      philatelist_collection_free(reloaded); philatelist_collection_revision_free(revision); return FALSE;
    }
    record_orm = philatelist_orm_open(config, error);
    if (record_orm == NULL || !philatelist_collection_repo_record_revision(record_orm, reloaded, "restore", error)) {
      if (record_orm) philatelist_orm_close(record_orm);
      philatelist_collection_free(reloaded); philatelist_collection_revision_free(revision); return FALSE;
    }
    philatelist_orm_close(record_orm); philatelist_collection_free(reloaded);
  }

  philatelist_collection_revision_free(revision);
  *restored = TRUE;
  return TRUE;
}

GPtrArray *
philatelist_collection_list_public(const PhilatelistConfig *config, GError **error)
{
  PhilatelistOrm *orm = philatelist_orm_open(config, error);
  GPtrArray *collections = NULL;
  if (orm == NULL) return NULL;
  collections = philatelist_collection_repo_list_public(orm, error);
  philatelist_orm_close(orm);
  return collections;
}

GPtrArray *
philatelist_collection_list_all(const PhilatelistConfig *config, GError **error)
{
  PhilatelistOrm *orm = philatelist_orm_open(config, error);
  GPtrArray *collections = NULL;
  if (orm == NULL) return NULL;
  collections = philatelist_collection_repo_list_all(orm, error);
  philatelist_orm_close(orm);
  return collections;
}

gboolean
philatelist_collection_get_public_by_slug(const PhilatelistConfig *config,
                                          const gchar *slug, PhilatelistCollection **collection, GError **error)
{
  gchar *normalized_slug = NULL;
  PhilatelistOrm *orm = NULL;
  gboolean ok = FALSE;

  g_return_val_if_fail(collection != NULL, FALSE);
  *collection = NULL;
  if (!philatelist_input_normalize(slug, 128, &normalized_slug, error)) return FALSE;
  orm = philatelist_orm_open(config, error);
  if (orm == NULL) { g_free(normalized_slug); return FALSE; }
  ok = philatelist_collection_repo_get_by_slug(orm, normalized_slug, TRUE, collection, error);
  philatelist_orm_close(orm);
  g_free(normalized_slug);
  return ok;
}

gboolean
philatelist_collection_get_by_slug(const PhilatelistConfig *config,
                                   const gchar *slug, PhilatelistCollection **collection, GError **error)
{
  gchar *normalized_slug = NULL;
  PhilatelistOrm *orm = NULL;
  gboolean ok = FALSE;

  g_return_val_if_fail(collection != NULL, FALSE);
  *collection = NULL;
  if (!philatelist_input_normalize(slug, 128, &normalized_slug, error)) return FALSE;
  orm = philatelist_orm_open(config, error);
  if (orm == NULL) { g_free(normalized_slug); return FALSE; }
  ok = philatelist_collection_repo_get_by_slug(orm, normalized_slug, FALSE, collection, error);
  philatelist_orm_close(orm);
  g_free(normalized_slug);
  return ok;
}

gboolean
philatelist_collection_get_by_id(const PhilatelistConfig *config,
                                 gint64 collection_id, PhilatelistCollection **collection, GError **error)
{
  PhilatelistOrm *orm = philatelist_orm_open(config, error);
  gboolean ok = FALSE;

  g_return_val_if_fail(collection != NULL, FALSE);
  *collection = NULL;
  if (orm == NULL) return FALSE;
  ok = philatelist_collection_repo_get_by_id(orm, collection_id, collection, error);
  philatelist_orm_close(orm);
  return ok;
}
