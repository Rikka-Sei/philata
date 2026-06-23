#ifndef PHILATA_STAMP_H
#define PHILATA_STAMP_H

#include <glib.h>

#include "philata/config.h"
#include "philata/exif.h"

G_BEGIN_DECLS

#define PHILATA_STAMP_ERROR philata_stamp_error_quark()

typedef enum {
  PHILATA_STAMP_ERROR_INVALID_TITLE,
  PHILATA_STAMP_ERROR_INVALID_DESCRIPTION,
  PHILATA_STAMP_ERROR_INVALID_IMAGE_PATH,
  PHILATA_STAMP_ERROR_COLLECTION_NOT_FOUND,
  PHILATA_STAMP_ERROR_NOT_FOUND
} PhilataStampError;

typedef struct {
  gint64 id;
  gint64 collection_id;
  gchar *title;
  gchar *description;
  gchar *image_path;
  gchar *exif_taken_at;
  gchar *exif_camera_make;
  gchar *exif_camera_model;
  gchar *exif_gps_latitude;  /* 默认不对公众展示，仅管理员可见 */
  gchar *exif_gps_longitude; /* 默认不对公众展示，仅管理员可见 */
} PhilataStamp;

GQuark philata_stamp_error_quark(void);

void philata_stamp_free(PhilataStamp *stamp);

gboolean philata_stamp_create(const PhilataConfig *config,
                                  gint64 collection_id,
                                  const gchar *title,
                                  const gchar *description,
                                  const gchar *image_path,
                                  gint64 *stamp_id,
                                  GError **error);

/* 更新邮票的标题与描述（不改动 image_path / EXIF）。title 为空时报 INVALID_TITLE。 */
gboolean philata_stamp_update(const PhilataConfig *config,
                                  gint64 stamp_id,
                                  const gchar *title,
                                  const gchar *description,
                                  GError **error);

/* 删除邮票：解除标签关联并删除记录，同时尽力删除对应的图片文件。 */
gboolean philata_stamp_delete(const PhilataConfig *config,
                                  gint64 stamp_id,
                                  GError **error);

/* 写入/覆盖某邮票的 EXIF 元数据（上传时自动提取，或管理员手动编辑后调用）。 */
gboolean philata_stamp_set_exif(const PhilataConfig *config,
                                    gint64 stamp_id,
                                    const PhilataExif *exif,
                                    GError **error);

GPtrArray *philata_stamp_list_for_collection(const PhilataConfig *config,
                                                 gint64 collection_id,
                                                 GError **error);

gboolean philata_stamp_get_by_id(const PhilataConfig *config,
                                     gint64 stamp_id,
                                     PhilataStamp **stamp,
                                     GError **error);

gboolean philata_stamp_get_public_by_id(const PhilataConfig *config,
                                            gint64 stamp_id,
                                            PhilataStamp **stamp,
                                            GError **error);

gboolean philata_stamp_image_visibility(const PhilataConfig *config,
                                            const gchar *image_path,
                                            gboolean *found,
                                            gboolean *is_public,
                                            gint64 *collection_id,
                                            GError **error);

G_END_DECLS

#endif
