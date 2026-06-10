#ifndef PHILATELIST_EXIF_H
#define PHILATELIST_EXIF_H

#include <glib.h>

G_BEGIN_DECLS

#define PHILATELIST_EXIF_ERROR philatelist_exif_error_quark()

typedef enum {
  PHILATELIST_EXIF_ERROR_DECODE /* 图像数据无法解码 */
} PhilatelistExifError;

/* 从图像中提取的关键 EXIF 字段；缺失的字段为 NULL。
 * GPS 字段默认不对公众展示（§4.5 / §0 决策），仅管理员可见。 */
typedef struct {
  gchar *taken_at;      /* exif:DateTimeOriginal，如 "2024:06:01 10:30:00" */
  gchar *camera_make;   /* exif:Make */
  gchar *camera_model;  /* exif:Model */
  gchar *gps_latitude;  /* exif:GPSLatitude */
  gchar *gps_longitude; /* exif:GPSLongitude */
} PhilatelistExif;

GQuark philatelist_exif_error_quark(void);

/* 从内存中的图像字节提取 EXIF。成功时 *out 为新分配的结构（即便所有字段缺失也返回
 * 非 NULL 的空结构），由调用方 philatelist_exif_free 释放；图像无法解码时返回 FALSE。 */
gboolean philatelist_exif_extract(const guint8 *data,
                                  gsize length,
                                  PhilatelistExif **out,
                                  GError **error);

void philatelist_exif_free(PhilatelistExif *exif);

G_END_DECLS

#endif /* PHILATELIST_EXIF_H */
