#include "philatelist/thumbnail.h"

#include <MagickWand/MagickWand.h>

#include "log.h"

static gpointer genesis_done = NULL;

GQuark
philatelist_thumbnail_error_quark(void)
{
  return g_quark_from_static_string("philatelist-thumbnail-error");
}

gboolean
philatelist_thumbnail_init(GError **error)
{
  if (g_atomic_pointer_get(&genesis_done) != NULL)
    return TRUE;

  if (g_atomic_pointer_compare_and_exchange(&genesis_done, NULL, GSIZE_TO_POINTER(1))) {
    MagickWandGenesis();
    philatelist_log_info("ImageMagick MagickWand initialized");
  }
  (void) error;
  return TRUE;
}

void
philatelist_thumbnail_shutdown(void)
{
  if (g_atomic_pointer_compare_and_exchange(&genesis_done, GSIZE_TO_POINTER(1), NULL)) {
    MagickWandTerminus();
  }
}

gboolean
philatelist_thumbnail_generate(const gchar *input_path,
                                const gchar *output_path,
                                guint target_width,
                                guint quality,
                                GError **error)
{
  MagickWand *wand = NULL;
  MagickBooleanType status;
  size_t orig_w, orig_h, new_h;

  g_return_val_if_fail(input_path != NULL, FALSE);
  g_return_val_if_fail(output_path != NULL, FALSE);
  g_return_val_if_fail(target_width > 0, FALSE);

  if (g_atomic_pointer_get(&genesis_done) == NULL) {
    g_set_error(error, PHILATELIST_THUMBNAIL_ERROR,
                PHILATELIST_THUMBNAIL_ERROR_INIT_FAILED,
                "MagickWand not initialized; call philatelist_thumbnail_init first");
    return FALSE;
  }

  wand = NewMagickWand();
  if (wand == NULL) {
    g_set_error(error, PHILATELIST_THUMBNAIL_ERROR,
                PHILATELIST_THUMBNAIL_ERROR_INIT_FAILED,
                "failed to create MagickWand");
    return FALSE;
  }

  status = MagickReadImage(wand, input_path);
  if (status == MagickFalse) {
    ExceptionType severity;
    char *desc = MagickGetException(wand, &severity);
    g_set_error(error, PHILATELIST_THUMBNAIL_ERROR,
                PHILATELIST_THUMBNAIL_ERROR_OPEN_FAILED,
                "%s", desc ? desc : "unknown error");
    if (desc) MagickRelinquishMemory(desc);
    DestroyMagickWand(wand);
    return FALSE;
  }

  orig_w = MagickGetImageWidth(wand);
  orig_h = MagickGetImageHeight(wand);

  new_h = (size_t)((double) target_width * (double) orig_h / (double) orig_w + 0.5);
  if (new_h < 1) new_h = 1;

  status = MagickResizeImage(wand, target_width, new_h, LanczosFilter);
  if (status == MagickFalse) {
    ExceptionType severity;
    char *desc = MagickGetException(wand, &severity);
    g_set_error(error, PHILATELIST_THUMBNAIL_ERROR,
                PHILATELIST_THUMBNAIL_ERROR_RESIZE_FAILED,
                "%s", desc ? desc : "unknown error");
    if (desc) MagickRelinquishMemory(desc);
    DestroyMagickWand(wand);
    return FALSE;
  }

  MagickSetImageCompressionQuality(wand, (size_t) quality);

  status = MagickWriteImage(wand, output_path);
  if (status == MagickFalse) {
    ExceptionType severity;
    char *desc = MagickGetException(wand, &severity);
    g_set_error(error, PHILATELIST_THUMBNAIL_ERROR,
                PHILATELIST_THUMBNAIL_ERROR_WRITE_FAILED,
                "%s", desc ? desc : "unknown error");
    if (desc) MagickRelinquishMemory(desc);
    DestroyMagickWand(wand);
    return FALSE;
  }

  DestroyMagickWand(wand);
  return TRUE;
}
