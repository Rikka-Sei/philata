#ifndef PHILATA_INPUT_H
#define PHILATA_INPUT_H

#include <glib.h>

G_BEGIN_DECLS

#define PHILATA_INPUT_ERROR philata_input_error_quark()

typedef enum {
  PHILATA_INPUT_ERROR_INVALID_UTF8,
  PHILATA_INPUT_ERROR_EMPTY,
  PHILATA_INPUT_ERROR_TOO_LONG,
  PHILATA_INPUT_ERROR_INVALID_INTEGER
} PhilataInputError;

GQuark philata_input_error_quark(void);

gboolean philata_input_normalize(const gchar *raw,
                                     gsize max_len,
                                     gchar **normalized,
                                     GError **error);

gboolean philata_input_parse_uint64(const gchar *raw,
                                        guint64 *value,
                                        GError **error);

G_END_DECLS

#endif
