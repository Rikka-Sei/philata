#ifndef PHILATELIST_STAMP_H
#define PHILATELIST_STAMP_H

#include <glib.h>

#include "philatelist/config.h"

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

G_END_DECLS

#endif
