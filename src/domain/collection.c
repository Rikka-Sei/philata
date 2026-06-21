#include "philata/collection.h"

#include "collection_repo.h"
#include "collection_repo.h"
#include "philata/input.h"
#include "philata/orm.h"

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
                PHILATA_COLLECTION_ERROR,
                PHILATA_COLLECTION_ERROR_INVALID_DESCRIPTION,
                "description must be valid UTF-8");
    return FALSE;
  }

  description = g_strstrip(g_strdup(raw_description));
  if (strlen(description) > 4096) {
    g_set_error(error,
                PHILATA_COLLECTION_ERROR,
                PHILATA_COLLECTION_ERROR_INVALID_DESCRIPTION,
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

  if (!philata_input_normalize(slug, 128, &normalized->slug, &local_error)) {
    g_set_error(error,
                PHILATA_COLLECTION_ERROR,
                PHILATA_COLLECTION_ERROR_INVALID_SLUG,
                "%s",
                local_error != NULL ? local_error->message : "invalid slug");
    g_clear_error(&local_error);
    return FALSE;
  }

  if (!slug_is_valid(normalized->slug)) {
    g_set_error(error,
                PHILATA_COLLECTION_ERROR,
                PHILATA_COLLECTION_ERROR_INVALID_SLUG,
                "slug must only contain lowercase letters, digits, and hyphens");
    normalized_collection_input_clear(normalized);
    return FALSE;
  }

  if (!philata_input_normalize(title, 255, &normalized->title, &local_error)) {
    g_set_error(error,
                PHILATA_COLLECTION_ERROR,
                PHILATA_COLLECTION_ERROR_INVALID_TITLE,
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
philata_collection_error_quark(void)
{
  return g_quark_from_static_string("philata-collection-error");
}

void
philata_collection_free(PhilataCollection *collection)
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
philata_collection_revision_free(PhilataCollectionRevision *revision)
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
philata_collection_create(const PhilataConfig *config,
                              const gchar *slug, const gchar *title,
                              const gchar *description, gboolean is_public,
                              gint64 *collection_id, GError **error)
{
  NormalizedCollectionInput input;
  PhilataOrm *orm = NULL;
  PhilataCollection *existing = NULL;
  gint64 created_id = 0;
  gboolean ok = FALSE;

  if (collection_id != NULL) *collection_id = 0;
  if (!normalize_collection_input(slug, title, description, &input, error)) return FALSE;

  orm = philata_orm_open(config, error);
  if (orm == NULL) { normalized_collection_input_clear(&input); return FALSE; }

  if (!philata_collection_get_by_slug(config, input.slug, &existing, error)) {
    philata_orm_close(orm); normalized_collection_input_clear(&input); return FALSE;
  }
  if (existing != NULL) {
    philata_collection_free(existing);
    g_set_error(error, PHILATA_COLLECTION_ERROR, PHILATA_COLLECTION_ERROR_ALREADY_EXISTS,
                "collection slug already exists: %s", input.slug);
    philata_orm_close(orm); normalized_collection_input_clear(&input); return FALSE;
  }

  ok = philata_collection_repo_create(orm, input.slug, input.title,
                                          input.description, is_public, &created_id, error);

  if (ok) {
    PhilataCollection *created = NULL;
    if (philata_collection_get_by_slug(config, input.slug, &created, error) && created != NULL) {
      PhilataOrm *record_orm = philata_orm_open(config, error);
      if (record_orm == NULL ||
          !philata_collection_repo_record_revision(record_orm, created, "create", error)) {
        if (record_orm) philata_orm_close(record_orm);
        philata_collection_free(created);
      } else {
        philata_orm_close(record_orm);
        if (collection_id != NULL) *collection_id = created->id;
        philata_collection_free(created);
        ok = TRUE;
      }
    }
  }

  philata_orm_close(orm);
  normalized_collection_input_clear(&input);
  return ok;
}

gboolean
philata_collection_update(const PhilataConfig *config,
                              const gchar *current_slug,
                              const gchar *new_slug,
                              const gchar *title,
                              const gchar *description,
                              gboolean is_public,
                              gboolean *updated,
                              GError **error)
{
  NormalizedCollectionInput input;
  PhilataCollection *existing = NULL;
  PhilataCollection *conflict = NULL;
  PhilataOrm *orm = NULL;
  gint changed = -1;
  gchar *updated_slug = NULL;

  g_return_val_if_fail(updated != NULL, FALSE);
  *updated = FALSE;

  if (!normalize_collection_input(new_slug, title, description, &input, error)) {
    return FALSE;
  }

  if (!philata_collection_get_by_slug(config, current_slug, &existing, error)) {
    normalized_collection_input_clear(&input);
    return FALSE;
  }
  if (existing == NULL) {
    normalized_collection_input_clear(&input);
    return TRUE;
  }

  /* 修改 slug 时要先做唯一性检查，避免把“更新自己”误判成冲突。 */
  if (g_strcmp0(existing->slug, input.slug) != 0) {
    if (!philata_collection_get_by_slug(config, input.slug, &conflict, error)) {
      philata_collection_free(existing);
      normalized_collection_input_clear(&input);
      return FALSE;
    }
    if (conflict != NULL) {
      philata_collection_free(conflict);
      philata_collection_free(existing);
      normalized_collection_input_clear(&input);
      g_set_error(error,
                  PHILATA_COLLECTION_ERROR,
                  PHILATA_COLLECTION_ERROR_ALREADY_EXISTS,
                  "collection slug already exists: %s",
                  input.slug);
      return FALSE;
    }
  }

  orm = philata_orm_open(config, error);
  if (orm == NULL) {
    philata_collection_free(existing);
    normalized_collection_input_clear(&input);
    return FALSE;
  }

  changed = philata_collection_repo_update(orm, existing->id, input.slug,
                                               input.title, input.description,
                                               is_public, error);
  updated_slug = g_strdup(input.slug);
  philata_orm_close(orm);
  philata_collection_free(existing);
  normalized_collection_input_clear(&input);

  if (!philata_orm_non_select_succeeded(changed)) {
    return FALSE;
  }

  *updated = changed > 0;
  if (*updated) {
    PhilataCollection *reloaded = NULL;
    PhilataOrm *record_orm = NULL;

    if (!philata_collection_get_by_slug(config, updated_slug, &reloaded, error)) {
      g_free(updated_slug);
      return FALSE;
    }
    if (reloaded == NULL) {
      g_free(updated_slug);
      return FALSE;
    }

    record_orm = philata_orm_open(config, error);
    if (record_orm == NULL ||
        !philata_collection_repo_record_revision(record_orm, reloaded, "update", error)) {
      if (record_orm != NULL) {
        philata_orm_close(record_orm);
      }
      philata_collection_free(reloaded);
      g_free(updated_slug);
      return FALSE;
    }

    philata_orm_close(record_orm);
    philata_collection_free(reloaded);
  }

  g_free(updated_slug);
  return TRUE;
}

gboolean
philata_collection_delete(const PhilataConfig *config,
                              const gchar *slug, gboolean *deleted, GError **error)
{
  PhilataCollection *existing = NULL;
  PhilataOrm *orm = NULL;
  gboolean ok = FALSE;

  g_return_val_if_fail(deleted != NULL, FALSE);
  *deleted = FALSE;

  if (!philata_collection_get_by_slug(config, slug, &existing, error)) return FALSE;
  if (existing == NULL) return TRUE;

  orm = philata_orm_open(config, error);
  if (orm == NULL) { philata_collection_free(existing); return FALSE; }

  if (!philata_orm_begin(orm, error)) {
    philata_orm_close(orm); philata_collection_free(existing); return FALSE;
  }

  ok = philata_collection_repo_record_revision(orm, existing, "delete", error);
  if (ok)
    ok = philata_collection_repo_delete_stamps_and_tags(orm, existing->id, error);
  if (ok)
    ok = philata_orm_non_select_succeeded(
      philata_collection_repo_delete_by_id(orm, existing->id, error));
  if (ok)
    ok = philata_orm_non_select_succeeded(
      philata_orm_execute_non_select(orm,
        "DELETE FROM tags WHERE id NOT IN (SELECT DISTINCT tag_id FROM stamp_tags)", error));

  if (ok) {
    ok = philata_orm_commit(orm, error);
  } else {
    philata_orm_rollback(orm);
  }

  philata_orm_close(orm);
  philata_collection_free(existing);
  if (!ok) return FALSE;

  *deleted = TRUE;
  return TRUE;
}

GPtrArray *
philata_collection_revision_list(const PhilataConfig *config,
                                     const gchar *slug, GError **error)
{
  gchar *normalized_slug = NULL;
  PhilataOrm *orm = NULL;
  GPtrArray *revisions = NULL;

  if (!philata_input_normalize(slug, 128, &normalized_slug, error))
    return NULL;

  orm = philata_orm_open(config, error);
  if (orm == NULL) { g_free(normalized_slug); return NULL; }

  revisions = philata_collection_repo_revision_list(orm, normalized_slug, error);
  philata_orm_close(orm);
  g_free(normalized_slug);
  return revisions;
}

gboolean
philata_collection_restore_revision(const PhilataConfig *config,
                                        gint64 revision_id, gboolean *restored, GError **error)
{
  PhilataOrm *orm = NULL;
  PhilataCollectionRevision *revision = NULL;
  PhilataCollection *current = NULL;
  PhilataCollection *slug_conflict = NULL;
  gboolean ok = FALSE;

  g_return_val_if_fail(restored != NULL, FALSE);
  *restored = FALSE;

  orm = philata_orm_open(config, error);
  if (orm == NULL) return FALSE;

  if (!philata_collection_repo_get_revision_by_id(orm, revision_id, &revision, error) || revision == NULL) {
    philata_orm_close(orm);
    return error == NULL || *error == NULL;
  }

  if (!philata_collection_get_by_id(config, revision->collection_id, &current, error)) {
    philata_collection_revision_free(revision);
    philata_orm_close(orm);
    return FALSE;
  }

  if (current != NULL && g_strcmp0(current->slug, revision->slug) != 0) {
    if (!philata_collection_get_by_slug(config, revision->slug, &slug_conflict, error)) {
      philata_collection_free(current); philata_collection_revision_free(revision);
      philata_orm_close(orm); return FALSE;
    }
    if (slug_conflict != NULL) {
      philata_collection_free(slug_conflict); philata_collection_free(current);
      philata_collection_revision_free(revision); philata_orm_close(orm);
      g_set_error(error, PHILATA_COLLECTION_ERROR, PHILATA_COLLECTION_ERROR_ALREADY_EXISTS,
                  "collection slug already exists: %s", revision->slug);
      return FALSE;
    }
  }

  if (!philata_orm_begin(orm, error)) {
    philata_collection_free(current); philata_collection_revision_free(revision);
    philata_orm_close(orm); return FALSE;
  }

  if (current != NULL) {
    ok = philata_orm_non_select_succeeded(
      philata_collection_repo_update(orm, current->id, revision->slug, revision->title,
                                         revision->description, revision->is_public, error));
  } else {
    ok = philata_collection_repo_create(orm, revision->slug, revision->title,
                                            revision->description, revision->is_public, NULL, error);
  }

  if (ok) ok = philata_orm_commit(orm, error);
  else philata_orm_rollback(orm);

  philata_collection_free(current); philata_orm_close(orm);
  if (!ok) { philata_collection_revision_free(revision); return FALSE; }

  {
    PhilataCollection *reloaded = NULL; PhilataOrm *record_orm = NULL;
    if (!philata_collection_get_by_slug(config, revision->slug, &reloaded, error) || reloaded == NULL) {
      philata_collection_free(reloaded); philata_collection_revision_free(revision); return FALSE;
    }
    record_orm = philata_orm_open(config, error);
    if (record_orm == NULL || !philata_collection_repo_record_revision(record_orm, reloaded, "restore", error)) {
      if (record_orm) philata_orm_close(record_orm);
      philata_collection_free(reloaded); philata_collection_revision_free(revision); return FALSE;
    }
    philata_orm_close(record_orm); philata_collection_free(reloaded);
  }

  philata_collection_revision_free(revision);
  *restored = TRUE;
  return TRUE;
}

GPtrArray *
philata_collection_list_public(const PhilataConfig *config, GError **error)
{
  PhilataOrm *orm = philata_orm_open(config, error);
  GPtrArray *collections = NULL;
  if (orm == NULL) return NULL;
  collections = philata_collection_repo_list_public(orm, error);
  philata_orm_close(orm);
  return collections;
}

GPtrArray *
philata_collection_list_all(const PhilataConfig *config, GError **error)
{
  PhilataOrm *orm = philata_orm_open(config, error);
  GPtrArray *collections = NULL;
  if (orm == NULL) return NULL;
  collections = philata_collection_repo_list_all(orm, error);
  philata_orm_close(orm);
  return collections;
}

gboolean
philata_collection_get_public_by_slug(const PhilataConfig *config,
                                          const gchar *slug, PhilataCollection **collection, GError **error)
{
  gchar *normalized_slug = NULL;
  PhilataOrm *orm = NULL;
  gboolean ok = FALSE;

  g_return_val_if_fail(collection != NULL, FALSE);
  *collection = NULL;
  if (!philata_input_normalize(slug, 128, &normalized_slug, error)) return FALSE;
  orm = philata_orm_open(config, error);
  if (orm == NULL) { g_free(normalized_slug); return FALSE; }
  ok = philata_collection_repo_get_by_slug(orm, normalized_slug, TRUE, collection, error);
  philata_orm_close(orm);
  g_free(normalized_slug);
  return ok;
}

gboolean
philata_collection_get_by_slug(const PhilataConfig *config,
                                   const gchar *slug, PhilataCollection **collection, GError **error)
{
  gchar *normalized_slug = NULL;
  PhilataOrm *orm = NULL;
  gboolean ok = FALSE;

  g_return_val_if_fail(collection != NULL, FALSE);
  *collection = NULL;
  if (!philata_input_normalize(slug, 128, &normalized_slug, error)) return FALSE;
  orm = philata_orm_open(config, error);
  if (orm == NULL) { g_free(normalized_slug); return FALSE; }
  ok = philata_collection_repo_get_by_slug(orm, normalized_slug, FALSE, collection, error);
  philata_orm_close(orm);
  g_free(normalized_slug);
  return ok;
}

gboolean
philata_collection_get_by_id(const PhilataConfig *config,
                                 gint64 collection_id, PhilataCollection **collection, GError **error)
{
  PhilataOrm *orm = philata_orm_open(config, error);
  gboolean ok = FALSE;

  g_return_val_if_fail(collection != NULL, FALSE);
  *collection = NULL;
  if (orm == NULL) return FALSE;
  ok = philata_collection_repo_get_by_id(orm, collection_id, collection, error);
  philata_orm_close(orm);
  return ok;
}
