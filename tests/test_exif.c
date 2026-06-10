#include <glib.h>

#include <MagickWand/MagickWand.h>

#include "philatelist/exif.h"
#include "philatelist/thumbnail.h"

/* 手工构造的 EXIF APP1 段：IFD0 含两个 ASCII 项 Make="Canon"、Model="M1"。
 * 这是测试用的确定性 fixture——ImageMagick 的 `-set exif:*` 并不会写回 EXIF 段，
 * 故直接按 TIFF/EXIF 字节布局构造。布局（小端）：
 *   FFE1 <len=0x34> "Exif\0\0"
 *   TIFF: "II" 42 IFD0@8
 *   IFD0: 2 项 | Make(ASCII[6] @0x26) | Model(ASCII[3] 内联 "M1\0") | nextIFD=0
 *   值区 @0x26: "Canon\0" */
static const guint8 EXIF_APP1[] = {
  0xFF, 0xE1, 0x00, 0x34,                         /* APP1 marker + 长度(0x34=52) */
  'E', 'x', 'i', 'f', 0x00, 0x00,                 /* "Exif\0\0" */
  0x49, 0x49, 0x2A, 0x00, 0x08, 0x00, 0x00, 0x00, /* TIFF: II, 42, IFD0 偏移=8 */
  0x02, 0x00,                                     /* IFD0：2 项 */
  0x0F, 0x01, 0x02, 0x00, 0x06, 0x00, 0x00, 0x00, /* Make  tag=0x010F ASCII count=6 */
  0x26, 0x00, 0x00, 0x00,                         /*        值偏移=0x26 */
  0x10, 0x01, 0x02, 0x00, 0x03, 0x00, 0x00, 0x00, /* Model tag=0x0110 ASCII count=3 */
  'M', '1', 0x00, 0x00,                           /*        内联值 "M1\0" */
  0x00, 0x00, 0x00, 0x00,                         /* 下一个 IFD = 0 */
  'C', 'a', 'n', 'o', 'n', 0x00                   /* Make 值 @0x26 */
};

/* 用 MagickWand 生成一张有效 JPEG，再把上面的 EXIF APP1 注入到 SOI 之后。 */
static GByteArray *
jpeg_with_exif(void)
{
  MagickWand *wand = NewMagickWand();
  PixelWand *background = NewPixelWand();
  unsigned char *blob = NULL;
  size_t blob_len = 0;
  GByteArray *out = g_byte_array_new();

  PixelSetColor(background, "red");
  MagickNewImage(wand, 16, 16, background);
  MagickSetImageFormat(wand, "JPEG");
  blob = MagickGetImageBlob(wand, &blob_len);

  g_assert_cmpuint(blob_len, >, 2);
  g_assert_cmpint(blob[0], ==, 0xFF); /* SOI */
  g_assert_cmpint(blob[1], ==, 0xD8);

  g_byte_array_append(out, blob, 2);                              /* SOI */
  g_byte_array_append(out, EXIF_APP1, sizeof(EXIF_APP1));         /* 注入 EXIF */
  g_byte_array_append(out, blob + 2, (guint) (blob_len - 2));     /* 其余图像数据 */

  MagickRelinquishMemory(blob);
  DestroyPixelWand(background);
  DestroyMagickWand(wand);
  return out;
}

static void
test_exif_extracts_camera_make_and_model(void)
{
  GByteArray *jpeg = NULL;
  PhilatelistExif *exif = NULL;
  GError *error = NULL;

  g_assert_true(philatelist_thumbnail_init(&error));
  g_assert_no_error(error);

  jpeg = jpeg_with_exif();
  g_assert_true(philatelist_exif_extract(jpeg->data, jpeg->len, &exif, &error));
  g_assert_no_error(error);
  g_assert_nonnull(exif);
  g_assert_cmpstr(exif->camera_make, ==, "Canon");
  g_assert_cmpstr(exif->camera_model, ==, "M1");
  /* fixture 未含这些字段，应为 NULL。 */
  g_assert_null(exif->taken_at);
  g_assert_null(exif->gps_latitude);
  g_assert_null(exif->gps_longitude);

  philatelist_exif_free(exif);
  g_byte_array_unref(jpeg);
}

static void
test_exif_returns_empty_for_image_without_exif(void)
{
  MagickWand *wand = NewMagickWand();
  PixelWand *background = NewPixelWand();
  unsigned char *blob = NULL;
  size_t blob_len = 0;
  PhilatelistExif *exif = NULL;
  GError *error = NULL;

  g_assert_true(philatelist_thumbnail_init(&error));
  g_assert_no_error(error);

  PixelSetColor(background, "blue");
  MagickNewImage(wand, 16, 16, background);
  MagickSetImageFormat(wand, "JPEG");
  blob = MagickGetImageBlob(wand, &blob_len);

  g_assert_true(philatelist_exif_extract(blob, blob_len, &exif, &error));
  g_assert_no_error(error);
  g_assert_nonnull(exif);
  g_assert_null(exif->camera_make);
  g_assert_null(exif->camera_model);

  philatelist_exif_free(exif);
  MagickRelinquishMemory(blob);
  DestroyPixelWand(background);
  DestroyMagickWand(wand);
}

static void
test_exif_rejects_non_image_data(void)
{
  static const guint8 junk[] = { 0x00, 0x01, 0x02, 0x03, 0x04, 0x05 };
  PhilatelistExif *exif = NULL;
  GError *error = NULL;

  g_assert_true(philatelist_thumbnail_init(&error));
  g_assert_no_error(error);

  g_assert_false(philatelist_exif_extract(junk, sizeof(junk), &exif, &error));
  g_assert_error(error, PHILATELIST_EXIF_ERROR, PHILATELIST_EXIF_ERROR_DECODE);
  g_assert_null(exif);
  g_clear_error(&error);
}

int
main(int argc, char **argv)
{
  g_test_init(&argc, &argv, NULL);

  g_test_add_func("/exif/extracts-camera-make-and-model",
                  test_exif_extracts_camera_make_and_model);
  g_test_add_func("/exif/returns-empty-for-image-without-exif",
                  test_exif_returns_empty_for_image_without_exif);
  g_test_add_func("/exif/rejects-non-image-data",
                  test_exif_rejects_non_image_data);

  return g_test_run();
}
