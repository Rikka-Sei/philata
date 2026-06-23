#include "philata/tag.h"

#include "philata/input.h"
#include "philata/orm.h"
#include "tag_repo.h"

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

  if (!philata_input_normalize(category, 128, &normalized->category, &local_error)) {
    g_set_error(error,
                PHILATA_TAG_ERROR,
                PHILATA_TAG_ERROR_INVALID_CATEGORY,
                "%s",
                local_error != NULL ? local_error->message : "invalid category");
    g_clear_error(&local_error);
    return FALSE;
  }

  if (!tag_fragment_valid(normalized->category)) {
    g_set_error(error,
                PHILATA_TAG_ERROR,
                PHILATA_TAG_ERROR_INVALID_CATEGORY,
                "category must only contain lowercase letters, digits, and hyphens");
    normalized_tag_input_clear(normalized);
    return FALSE;
  }

  if (!philata_input_normalize(value, 255, &normalized->value, &local_error)) {
    g_set_error(error,
                PHILATA_TAG_ERROR,
                PHILATA_TAG_ERROR_INVALID_VALUE,
                "%s",
                local_error != NULL ? local_error->message : "invalid value");
    g_clear_error(&local_error);
    normalized_tag_input_clear(normalized);
    return FALSE;
  }

  if (!tag_fragment_valid(normalized->value)) {
    g_set_error(error,
                PHILATA_TAG_ERROR,
                PHILATA_TAG_ERROR_INVALID_VALUE,
                "value must only contain lowercase letters, digits, and hyphens");
    normalized_tag_input_clear(normalized);
    return FALSE;
  }

  return TRUE;
}

GQuark
philata_tag_error_quark(void)
{
  return g_quark_from_static_string("philata-tag-error");
}

void
philata_tag_free(PhilataTag *tag)
{
  if (tag == NULL) {
    return;
  }

  g_free(tag->category);
  g_free(tag->value);
  g_free(tag);
}

gboolean
philata_tag_attach_to_stamp(const PhilataConfig *config,
                                gint64 stamp_id,
                                const gchar *category,
                                const gchar *value,
                                gint64 *tag_id,
                                GError **error)
{
  NormalizedTagInput normalized;
  PhilataOrm *orm = NULL;
  PhilataStamp *stamp = NULL;
  gint64 resolved_tag_id = 0;
  gboolean tag_found = FALSE;
  gboolean already_attached = FALSE;
  gboolean ok = FALSE;

  if (tag_id != NULL) *tag_id = 0;
  if (!normalize_tag_input(category, value, &normalized, error)) return FALSE;
  if (!philata_stamp_get_by_id(config, stamp_id, &stamp, error) || stamp == NULL) {
    g_clear_error(error);
    normalized_tag_input_clear(&normalized);
    g_set_error(error, PHILATA_TAG_ERROR, PHILATA_TAG_ERROR_STAMP_NOT_FOUND, "stamp does not exist");
    return FALSE;
  }
  philata_stamp_free(stamp);
  orm = philata_orm_open(config, error);
  if (orm == NULL) { normalized_tag_input_clear(&normalized); return FALSE; }

  if (!philata_tag_repo_find_id(orm, normalized.category, normalized.value,
                                    &resolved_tag_id, &tag_found, error)) {
    philata_orm_close(orm);
    normalized_tag_input_clear(&normalized);
    return FALSE;
  }

  if (!tag_found) {
    if (!philata_tag_repo_create(orm, normalized.category, normalized.value,
                                     &resolved_tag_id, error)) {
      philata_orm_close(orm);
      normalized_tag_input_clear(&normalized);
      return FALSE;
    }
  }

  if (!philata_tag_repo_stamp_has_tag(orm, stamp_id, resolved_tag_id,
                                          &already_attached, error)) {
    philata_orm_close(orm);
    normalized_tag_input_clear(&normalized);
    return FALSE;
  }

  if (already_attached) {
    ok = TRUE;
  } else {
    ok = philata_orm_non_select_succeeded(
           philata_tag_repo_attach_to_stamp(orm, stamp_id, resolved_tag_id, error));
  }

  if (ok && tag_id != NULL) *tag_id = resolved_tag_id;
  philata_orm_close(orm);
  normalized_tag_input_clear(&normalized);
  return ok;
}

gboolean
philata_tag_detach_from_stamp(const PhilataConfig *config,
                                  gint64 stamp_id,
                                  const gchar *category,
                                  const gchar *value,
                                  GError **error)
{
  NormalizedTagInput normalized;
  PhilataOrm *orm = NULL;
  gint64 resolved_tag_id = 0;
  gboolean tag_found = FALSE;
  gboolean ok = FALSE;

  if (!normalize_tag_input(category, value, &normalized, error)) return FALSE;

  orm = philata_orm_open(config, error);
  if (orm == NULL) { normalized_tag_input_clear(&normalized); return FALSE; }

  if (!philata_tag_repo_find_id(orm, normalized.category, normalized.value,
                                    &resolved_tag_id, &tag_found, error)) {
    philata_orm_close(orm);
    normalized_tag_input_clear(&normalized);
    return FALSE;
  }

  if (!tag_found) {
    /* 标签本身不存在，自然也没有关联，幂等地视为解除成功。 */
    ok = TRUE;
  } else {
    ok = philata_orm_non_select_succeeded(
           philata_tag_repo_detach_from_stamp(orm, stamp_id, resolved_tag_id, error));
  }

  philata_orm_close(orm);
  normalized_tag_input_clear(&normalized);
  return ok;
}

GPtrArray *
philata_tag_list_for_stamp(const PhilataConfig *config,
                               gint64 stamp_id, GError **error)
{
  PhilataOrm *orm = philata_orm_open(config, error);
  GPtrArray *tags = NULL;
  if (orm == NULL) return NULL;
  tags = philata_tag_repo_list_for_stamp(orm, stamp_id, error);
  philata_orm_close(orm);
  return tags;
}

GPtrArray *
philata_tag_list_all(const PhilataConfig *config, GError **error)
{
  PhilataOrm *orm = philata_orm_open(config, error);
  GPtrArray *tags = NULL;
  if (orm == NULL) return NULL;
  tags = philata_tag_repo_list_all(orm, error);
  philata_orm_close(orm);
  return tags;
}

gboolean
philata_tag_find(const PhilataConfig *config,
                     const gchar *category, const gchar *value,
                     PhilataTag **tag, GError **error)
{
  NormalizedTagInput normalized;
  PhilataOrm *orm = NULL;
  gint64 tag_id = 0;
  gboolean found = FALSE;

  g_return_val_if_fail(tag != NULL, FALSE);
  *tag = NULL;
  if (!normalize_tag_input(category, value, &normalized, error)) return FALSE;
  orm = philata_orm_open(config, error);
  if (orm == NULL) { normalized_tag_input_clear(&normalized); return FALSE; }

  if (philata_tag_repo_find_id(orm, normalized.category, normalized.value,
                                   &tag_id, &found, error) && found) {
    *tag = g_new0(PhilataTag, 1);
    (*tag)->id = tag_id;
    (*tag)->category = g_strdup(normalized.category);
    (*tag)->value = g_strdup(normalized.value);
  }

  philata_orm_close(orm);
  normalized_tag_input_clear(&normalized);
  return error == NULL || *error == NULL;
}

GPtrArray *
philata_tag_list_public_stamps(const PhilataConfig *config,
                                   const gchar *category, const gchar *value,
                                   GError **error)
{
  NormalizedTagInput normalized;
  PhilataOrm *orm = NULL;
  GPtrArray *stamps = NULL;

  if (!normalize_tag_input(category, value, &normalized, error)) return NULL;
  orm = philata_orm_open(config, error);
  if (orm == NULL) { normalized_tag_input_clear(&normalized); return NULL; }

  stamps = philata_tag_repo_list_public_stamps(orm, normalized.category,
                                                   normalized.value, error);
  philata_orm_close(orm);
  normalized_tag_input_clear(&normalized);
  return stamps;
}
