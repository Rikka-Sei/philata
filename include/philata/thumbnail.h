#ifndef PHILATA_THUMBNAIL_H
#define PHILATA_THUMBNAIL_H

#include <glib.h>

G_BEGIN_DECLS

#define PHILATA_THUMBNAIL_ERROR philata_thumbnail_error_quark()

typedef enum {
  PHILATA_THUMBNAIL_ERROR_INIT_FAILED,
  PHILATA_THUMBNAIL_ERROR_OPEN_FAILED,
  PHILATA_THUMBNAIL_ERROR_RESIZE_FAILED,
  PHILATA_THUMBNAIL_ERROR_WRITE_FAILED
} PhilataThumbnailError;

GQuark philata_thumbnail_error_quark(void);

gboolean philata_thumbnail_init(GError **error);
void philata_thumbnail_shutdown(void);

gboolean philata_thumbnail_generate(const gchar *input_path,
                                         const gchar *output_path,
                                         guint target_width,
                                         guint quality,
                                         GError **error);

G_END_DECLS

#endif
