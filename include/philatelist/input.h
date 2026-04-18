#ifndef PHILATELIST_INPUT_H
#define PHILATELIST_INPUT_H

#include <glib.h>

G_BEGIN_DECLS

#define PHILATELIST_INPUT_ERROR philatelist_input_error_quark()

typedef enum {
  PHILATELIST_INPUT_ERROR_INVALID_UTF8,
  PHILATELIST_INPUT_ERROR_EMPTY,
  PHILATELIST_INPUT_ERROR_TOO_LONG,
  PHILATELIST_INPUT_ERROR_INVALID_INTEGER
} PhilatelistInputError;

GQuark philatelist_input_error_quark(void);

gboolean philatelist_input_normalize(const gchar *raw,
                                     gsize max_len,
                                     gchar **normalized,
                                     GError **error);

gboolean philatelist_input_parse_uint64(const gchar *raw,
                                        guint64 *value,
                                        GError **error);

G_END_DECLS

#endif
