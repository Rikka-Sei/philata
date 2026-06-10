#include "philatelist/exif.h"

#include <MagickWand/MagickWand.h>

#include "philatelist/thumbnail.h"

static gchar *
dup_image_property(MagickWand *wand, const char *name)
{
  char *value = MagickGetImageProperty(wand, name);
  gchar *result = NULL;

  if (value != NULL) {
    if (value[0] != '\0') {
      result = g_strdup(value);
    }
    MagickRelinquishMemory(value);
  }
  return result;
}

GQuark
philatelist_exif_error_quark(void)
{
  return g_quark_from_static_string("philatelist-exif-error");
}

gboolean
philatelist_exif_extract(const guint8 *data,
                         gsize length,
                         PhilatelistExif **out,
                         GError **error)
{
  MagickWand *wand = NULL;
  PhilatelistExif *exif = NULL;

  g_return_val_if_fail(data != NULL, FALSE);
  g_return_val_if_fail(out != NULL, FALSE);

  /* 复用缩略图子系统的幂等 MagickWand genesis，避免重复初始化/终止失衡。 */
  philatelist_thumbnail_init(NULL);

  wand = NewMagickWand();
  if (MagickReadImageBlob(wand, data, length) == MagickFalse) {
    DestroyMagickWand(wand);
    g_set_error(error,
                PHILATELIST_EXIF_ERROR,
                PHILATELIST_EXIF_ERROR_DECODE,
                "无法解码图像以提取 EXIF");
    return FALSE;
  }

  exif = g_new0(PhilatelistExif, 1);
  exif->camera_make = dup_image_property(wand, "exif:Make");
  exif->camera_model = dup_image_property(wand, "exif:Model");
  exif->taken_at = dup_image_property(wand, "exif:DateTimeOriginal");
  exif->gps_latitude = dup_image_property(wand, "exif:GPSLatitude");
  exif->gps_longitude = dup_image_property(wand, "exif:GPSLongitude");

  DestroyMagickWand(wand);
  *out = exif;
  return TRUE;
}

void
philatelist_exif_free(PhilatelistExif *exif)
{
  if (exif == NULL) {
    return;
  }
  g_free(exif->taken_at);
  g_free(exif->camera_make);
  g_free(exif->camera_model);
  g_free(exif->gps_latitude);
  g_free(exif->gps_longitude);
  g_free(exif);
}
