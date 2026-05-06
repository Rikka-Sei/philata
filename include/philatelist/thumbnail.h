#ifndef PHILATELIST_THUMBNAIL_H
#define PHILATELIST_THUMBNAIL_H

#include <glib.h>

G_BEGIN_DECLS

#define PHILATELIST_THUMBNAIL_ERROR philatelist_thumbnail_error_quark()

typedef enum {
  PHILATELIST_THUMBNAIL_ERROR_INIT_FAILED,
  PHILATELIST_THUMBNAIL_ERROR_OPEN_FAILED,
  PHILATELIST_THUMBNAIL_ERROR_RESIZE_FAILED,
  PHILATELIST_THUMBNAIL_ERROR_WRITE_FAILED
} PhilatelistThumbnailError;

GQuark philatelist_thumbnail_error_quark(void);

gboolean philatelist_thumbnail_init(GError **error);
void philatelist_thumbnail_shutdown(void);

gboolean philatelist_thumbnail_generate(const gchar *input_path,
                                         const gchar *output_path,
                                         guint target_width,
                                         guint quality,
                                         GError **error);

G_END_DECLS

#endif
