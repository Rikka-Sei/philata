#ifndef PHILATA_STORAGE_H
#define PHILATA_STORAGE_H

#include <glib.h>

#include "philata/config.h"

G_BEGIN_DECLS

#define PHILATA_STORAGE_ERROR philata_storage_error_quark()

typedef enum {
  PHILATA_STORAGE_ERROR_INVALID_FILENAME,
  PHILATA_STORAGE_ERROR_UNSUPPORTED_FORMAT,
  PHILATA_STORAGE_ERROR_WRITE_FAILED,
  PHILATA_STORAGE_ERROR_CONFIG
} PhilataStorageError;

GQuark philata_storage_error_quark(void);

gboolean philata_storage_store_image(const PhilataConfig *config,
                                         const gchar *original_filename,
                                         const guint8 *data,
                                         gsize data_len,
                                         gchar **relative_path,
                                         GError **error);

gchar *philata_storage_absolute_path(const PhilataConfig *config,
                                         const gchar *relative_path);

gboolean philata_storage_read_image(const PhilataConfig *config,
                                        const gchar *relative_path,
                                        guint8 **data,
                                        gsize *data_len,
                                        GError **error);

const gchar *philata_storage_backend_name(const PhilataConfig *config);

G_END_DECLS

#endif
