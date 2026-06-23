#include "philata/stamp.h"
#include <glib/gstdio.h>

#include "philata/collection.h"
#include "philata/input.h"
#include "philata/orm.h"
#include "philata/storage.h"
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
                        PhilataStampError code,
                        GError **error)
{
  gchar *value = NULL;

  if (raw == NULL) {
    *normalized = g_strdup("");
    return TRUE;
  }

  if (!g_utf8_validate(raw, -1, NULL)) {
    g_set_error(error,
                PHILATA_STAMP_ERROR,
                code,
                "field must be valid UTF-8");
    return FALSE;
  }

  value = g_strstrip(g_strdup(raw));
  if (strlen(value) > max_length) {
    g_set_error(error,
                PHILATA_STAMP_ERROR,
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

  if (!philata_input_normalize(title, 255, &normalized->title, &local_error)) {
    g_set_error(error,
                PHILATA_STAMP_ERROR,
                PHILATA_STAMP_ERROR_INVALID_TITLE,
                "%s",
                local_error != NULL ? local_error->message : "invalid title");
    g_clear_error(&local_error);
    return FALSE;
  }

  if (!normalize_optional_text(description,
                               4096,
                               &normalized->description,
                               PHILATA_STAMP_ERROR_INVALID_DESCRIPTION,
                               error) ||
      !normalize_optional_text(image_path,
                               1024,
                               &normalized->image_path,
                               PHILATA_STAMP_ERROR_INVALID_IMAGE_PATH,
                               error)) {
    normalized_stamp_input_clear(normalized);
    return FALSE;
  }

  return TRUE;
}

GQuark
philata_stamp_error_quark(void)
{
  return g_quark_from_static_string("philata-stamp-error");
}

void
philata_stamp_free(PhilataStamp *stamp)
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
philata_stamp_create(const PhilataConfig *config,
                         gint64 collection_id,
                         const gchar *title,
                         const gchar *description,
                         const gchar *image_path,
                         gint64 *stamp_id,
                         GError **error)
{
  NormalizedStampInput input;
  PhilataOrm *orm = NULL;
  PhilataCollection *collection = NULL;

  if (stamp_id != NULL) { *stamp_id = 0; }

  if (!normalize_stamp_input(title, description, image_path, &input, error))
    return FALSE;

  if (!philata_collection_get_by_id(config, collection_id, &collection, error) || collection == NULL) {
    g_clear_error(error);
    normalized_stamp_input_clear(&input);
    g_set_error(error, PHILATA_STAMP_ERROR, PHILATA_STAMP_ERROR_COLLECTION_NOT_FOUND,
                "collection does not exist");
    return FALSE;
  }
  philata_collection_free(collection);

  orm = philata_orm_open(config, error);
  if (orm == NULL) { normalized_stamp_input_clear(&input); return FALSE; }

  gboolean ok = philata_stamp_repo_create(orm, collection_id,
                                              input.title, input.description,
                                              input.image_path, stamp_id, error);
  philata_orm_close(orm);
  normalized_stamp_input_clear(&input);
  return ok;
}

gboolean
philata_stamp_update(const PhilataConfig *config,
                         gint64 stamp_id,
                         const gchar *title,
                         const gchar *description,
                         GError **error)
{
  gchar *normalized_title = NULL;
  gchar *normalized_description = NULL;
  GError *local_error = NULL;
  PhilataOrm *orm = NULL;
  gboolean ok = FALSE;

  /* 标题必填：空白/空字符串归一化失败即视为非法标题。 */
  if (!philata_input_normalize(title, 255, &normalized_title, &local_error)) {
    g_set_error(error,
                PHILATA_STAMP_ERROR,
                PHILATA_STAMP_ERROR_INVALID_TITLE,
                "%s",
                local_error != NULL ? local_error->message : "invalid title");
    g_clear_error(&local_error);
    return FALSE;
  }

  /* 描述可选，沿用 create 的归一化（去空白、长度上限）。 */
  if (!normalize_optional_text(description,
                               4096,
                               &normalized_description,
                               PHILATA_STAMP_ERROR_INVALID_DESCRIPTION,
                               error)) {
    g_free(normalized_title);
    return FALSE;
  }

  orm = philata_orm_open(config, error);
  if (orm == NULL) {
    g_free(normalized_title);
    g_free(normalized_description);
    return FALSE;
  }

  ok = philata_stamp_repo_update(orm, stamp_id,
                                     normalized_title, normalized_description, error);

  philata_orm_close(orm);
  g_free(normalized_title);
  g_free(normalized_description);
  return ok;
}

gboolean
philata_stamp_delete(const PhilataConfig *config,
                         gint64 stamp_id,
                         GError **error)
{
  PhilataOrm *orm = NULL;
  PhilataStamp *stamp = NULL;
  gchar *image_path = NULL;
  gboolean ok = FALSE;

  orm = philata_orm_open(config, error);
  if (orm == NULL) {
    return FALSE;
  }

  /* 先取出图片路径（提交后再删磁盘文件）。不存在则视为幂等成功。 */
  if (!philata_stamp_repo_get_by_id(orm, stamp_id, FALSE, &stamp, error)) {
    philata_orm_close(orm);
    return FALSE;
  }
  if (stamp == NULL) {
    philata_orm_close(orm);
    return TRUE;
  }
  if (stamp->image_path != NULL && stamp->image_path[0] != '\0') {
    image_path = g_strdup(stamp->image_path);
  }
  philata_stamp_free(stamp);

  /* 事务内先解除标签关联，再删除邮票本身。 */
  if (!philata_orm_begin(orm, error)) {
    philata_orm_close(orm);
    g_free(image_path);
    return FALSE;
  }

  ok = philata_stamp_repo_delete(orm, stamp_id, error);

  if (ok) {
    ok = philata_orm_commit(orm, error);
  } else {
    philata_orm_rollback(orm);
  }

  philata_orm_close(orm);

  if (!ok) {
    g_free(image_path);
    return FALSE;
  }

  /* 尽力删除图片文件：失败不回滚 DB，仅记录告警。image_path 为空则跳过。 */
  if (image_path != NULL) {
    gchar *absolute_path = philata_storage_absolute_path(config, image_path);
    if (absolute_path != NULL) {
      if (g_remove(absolute_path) != 0) {
        g_warning("无法删除邮票图片文件: %s", absolute_path);
      }
      g_free(absolute_path);
    }
  }
  g_free(image_path);

  return TRUE;
}

gboolean
philata_stamp_set_exif(const PhilataConfig *config,
                           gint64 stamp_id,
                           const PhilataExif *exif,
                           GError **error)
{
  PhilataOrm *orm = NULL;
  gboolean ok = FALSE;

  g_return_val_if_fail(exif != NULL, FALSE);

  orm = philata_orm_open(config, error);
  if (orm == NULL) {
    return FALSE;
  }

  ok = philata_stamp_repo_update_exif(orm, stamp_id, exif, error);
  philata_orm_close(orm);
  return ok;
}

GPtrArray *
philata_stamp_list_for_collection(const PhilataConfig *config,
                                      gint64 collection_id,
                                      GError **error)
{
  PhilataOrm *orm = philata_orm_open(config, error);
  GPtrArray *stamps = NULL;

  if (orm == NULL)
    return NULL;

  stamps = philata_stamp_repo_list_for_collection(orm, collection_id, error);
  philata_orm_close(orm);
  return stamps;
}

gboolean
philata_stamp_get_by_id(const PhilataConfig *config,
                            gint64 stamp_id,
                            PhilataStamp **stamp,
                            GError **error)
{
  PhilataOrm *orm = philata_orm_open(config, error);
  gboolean ok = FALSE;

  if (orm == NULL) {
    g_return_val_if_fail(stamp != NULL, FALSE);
    *stamp = NULL;
    return FALSE;
  }

  g_return_val_if_fail(stamp != NULL, FALSE);
  *stamp = NULL;
  ok = philata_stamp_repo_get_by_id(orm, stamp_id, FALSE, stamp, error);
  philata_orm_close(orm);
  return ok;
}

gboolean
philata_stamp_get_public_by_id(const PhilataConfig *config,
                                   gint64 stamp_id,
                                   PhilataStamp **stamp,
                                   GError **error)
{
  PhilataOrm *orm = philata_orm_open(config, error);
  gboolean ok = FALSE;

  if (orm == NULL) {
    g_return_val_if_fail(stamp != NULL, FALSE);
    *stamp = NULL;
    return FALSE;
  }

  g_return_val_if_fail(stamp != NULL, FALSE);
  *stamp = NULL;
  ok = philata_stamp_repo_get_by_id(orm, stamp_id, TRUE, stamp, error);
  philata_orm_close(orm);
  return ok;
}

gboolean
philata_stamp_image_visibility(const PhilataConfig *config,
                                   const gchar *image_path,
                                   gboolean *found,
                                   gboolean *is_public,
                                   gint64 *collection_id,
                                   GError **error)
{
  PhilataOrm *orm = NULL;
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

  orm = philata_orm_open(config, error);
  if (orm == NULL) {
    return FALSE;
  }

  ok = philata_stamp_repo_image_visibility(orm, image_path, found, is_public, collection_id, error);
  philata_orm_close(orm);
  return ok;
}
