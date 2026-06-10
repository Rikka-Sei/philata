#ifndef PHILATELIST_STAMP_H
#define PHILATELIST_STAMP_H

#include <glib.h>

#include "philatelist/config.h"
#include "philatelist/exif.h"

G_BEGIN_DECLS

#define PHILATELIST_STAMP_ERROR philatelist_stamp_error_quark()

typedef enum {
  PHILATELIST_STAMP_ERROR_INVALID_TITLE,
  PHILATELIST_STAMP_ERROR_INVALID_DESCRIPTION,
  PHILATELIST_STAMP_ERROR_INVALID_IMAGE_PATH,
  PHILATELIST_STAMP_ERROR_COLLECTION_NOT_FOUND,
  PHILATELIST_STAMP_ERROR_NOT_FOUND
} PhilatelistStampError;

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
} PhilatelistStamp;

GQuark philatelist_stamp_error_quark(void);

void philatelist_stamp_free(PhilatelistStamp *stamp);

gboolean philatelist_stamp_create(const PhilatelistConfig *config,
                                  gint64 collection_id,
                                  const gchar *title,
                                  const gchar *description,
                                  const gchar *image_path,
                                  gint64 *stamp_id,
                                  GError **error);

/* 写入/覆盖某邮票的 EXIF 元数据（上传时自动提取，或管理员手动编辑后调用）。 */
gboolean philatelist_stamp_set_exif(const PhilatelistConfig *config,
                                    gint64 stamp_id,
                                    const PhilatelistExif *exif,
                                    GError **error);

GPtrArray *philatelist_stamp_list_for_collection(const PhilatelistConfig *config,
                                                 gint64 collection_id,
                                                 GError **error);

gboolean philatelist_stamp_get_by_id(const PhilatelistConfig *config,
                                     gint64 stamp_id,
                                     PhilatelistStamp **stamp,
                                     GError **error);

gboolean philatelist_stamp_get_public_by_id(const PhilatelistConfig *config,
                                            gint64 stamp_id,
                                            PhilatelistStamp **stamp,
                                            GError **error);

gboolean philatelist_stamp_image_visibility(const PhilatelistConfig *config,
                                            const gchar *image_path,
                                            gboolean *found,
                                            gboolean *is_public,
                                            gint64 *collection_id,
                                            GError **error);

G_END_DECLS

#endif
