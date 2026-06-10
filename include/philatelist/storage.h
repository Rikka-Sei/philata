#ifndef PHILATELIST_STORAGE_H
#define PHILATELIST_STORAGE_H

#include <glib.h>

#include "philatelist/config.h"

G_BEGIN_DECLS

#define PHILATELIST_STORAGE_ERROR philatelist_storage_error_quark()

typedef enum {
  PHILATELIST_STORAGE_ERROR_INVALID_FILENAME,
  PHILATELIST_STORAGE_ERROR_UNSUPPORTED_FORMAT,
  PHILATELIST_STORAGE_ERROR_WRITE_FAILED,
  PHILATELIST_STORAGE_ERROR_CONFIG
} PhilatelistStorageError;

GQuark philatelist_storage_error_quark(void);

gboolean philatelist_storage_store_image(const PhilatelistConfig *config,
                                         const gchar *original_filename,
                                         const guint8 *data,
                                         gsize data_len,
                                         gchar **relative_path,
                                         GError **error);

gchar *philatelist_storage_absolute_path(const PhilatelistConfig *config,
                                         const gchar *relative_path);

gboolean philatelist_storage_read_image(const PhilatelistConfig *config,
                                        const gchar *relative_path,
                                        guint8 **data,
                                        gsize *data_len,
                                        GError **error);

const gchar *philatelist_storage_backend_name(const PhilatelistConfig *config);

G_END_DECLS

#endif
