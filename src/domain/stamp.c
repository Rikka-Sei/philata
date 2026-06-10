#include "philatelist/stamp.h"

#include "philatelist/collection.h"
#include "philatelist/input.h"
#include "philatelist/orm.h"
#include "stamp_repo.h"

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
  g_free(stamp->exif_taken_at);
  g_free(stamp->exif_camera_make);
  g_free(stamp->exif_camera_model);
  g_free(stamp->exif_gps_latitude);
  g_free(stamp->exif_gps_longitude);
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
  PhilatelistOrm *orm = NULL;
  PhilatelistCollection *collection = NULL;

  if (stamp_id != NULL) { *stamp_id = 0; }

  if (!normalize_stamp_input(title, description, image_path, &input, error))
    return FALSE;

  if (!philatelist_collection_get_by_id(config, collection_id, &collection, error) || collection == NULL) {
    g_clear_error(error);
    normalized_stamp_input_clear(&input);
    g_set_error(error, PHILATELIST_STAMP_ERROR, PHILATELIST_STAMP_ERROR_COLLECTION_NOT_FOUND,
                "collection does not exist");
    return FALSE;
  }
  philatelist_collection_free(collection);

  orm = philatelist_orm_open(config, error);
  if (orm == NULL) { normalized_stamp_input_clear(&input); return FALSE; }

  gboolean ok = philatelist_stamp_repo_create(orm, collection_id,
                                              input.title, input.description,
                                              input.image_path, stamp_id, error);
  philatelist_orm_close(orm);
  normalized_stamp_input_clear(&input);
  return ok;
}

gboolean
philatelist_stamp_set_exif(const PhilatelistConfig *config,
                           gint64 stamp_id,
                           const PhilatelistExif *exif,
                           GError **error)
{
  PhilatelistOrm *orm = NULL;
  gboolean ok = FALSE;

  g_return_val_if_fail(exif != NULL, FALSE);

  orm = philatelist_orm_open(config, error);
  if (orm == NULL) {
    return FALSE;
  }

  ok = philatelist_stamp_repo_update_exif(orm, stamp_id, exif, error);
  philatelist_orm_close(orm);
  return ok;
}

GPtrArray *
philatelist_stamp_list_for_collection(const PhilatelistConfig *config,
                                      gint64 collection_id,
                                      GError **error)
{
  PhilatelistOrm *orm = philatelist_orm_open(config, error);
  GPtrArray *stamps = NULL;

  if (orm == NULL)
    return NULL;

  stamps = philatelist_stamp_repo_list_for_collection(orm, collection_id, error);
  philatelist_orm_close(orm);
  return stamps;
}

gboolean
philatelist_stamp_get_by_id(const PhilatelistConfig *config,
                            gint64 stamp_id,
                            PhilatelistStamp **stamp,
                            GError **error)
{
  PhilatelistOrm *orm = philatelist_orm_open(config, error);
  gboolean ok = FALSE;

  if (orm == NULL) {
    g_return_val_if_fail(stamp != NULL, FALSE);
    *stamp = NULL;
    return FALSE;
  }

  g_return_val_if_fail(stamp != NULL, FALSE);
  *stamp = NULL;
  ok = philatelist_stamp_repo_get_by_id(orm, stamp_id, FALSE, stamp, error);
  philatelist_orm_close(orm);
  return ok;
}

gboolean
philatelist_stamp_get_public_by_id(const PhilatelistConfig *config,
                                   gint64 stamp_id,
                                   PhilatelistStamp **stamp,
                                   GError **error)
{
  PhilatelistOrm *orm = philatelist_orm_open(config, error);
  gboolean ok = FALSE;

  if (orm == NULL) {
    g_return_val_if_fail(stamp != NULL, FALSE);
    *stamp = NULL;
    return FALSE;
  }

  g_return_val_if_fail(stamp != NULL, FALSE);
  *stamp = NULL;
  ok = philatelist_stamp_repo_get_by_id(orm, stamp_id, TRUE, stamp, error);
  philatelist_orm_close(orm);
  return ok;
}

gboolean
philatelist_stamp_image_visibility(const PhilatelistConfig *config,
                                   const gchar *image_path,
                                   gboolean *found,
                                   gboolean *is_public,
                                   gint64 *collection_id,
                                   GError **error)
{
  PhilatelistOrm *orm = NULL;
  gboolean ok = FALSE;

  g_return_val_if_fail(found != NULL, FALSE);

  *found = FALSE;
  if (is_public != NULL) {
    *is_public = FALSE;
  }
  if (collection_id != NULL) {
    *collection_id = 0;
  }

  if (image_path == NULL || image_path[0] == '\0') {
    return TRUE;
  }

  orm = philatelist_orm_open(config, error);
  if (orm == NULL) {
    return FALSE;
  }

  ok = philatelist_stamp_repo_image_visibility(orm, image_path, found, is_public, collection_id, error);
  philatelist_orm_close(orm);
  return ok;
}
