#ifndef PHILATA_IMAGE_POLICY_H
#define PHILATA_IMAGE_POLICY_H

#include <glib.h>

#include "philata/config.h"

G_BEGIN_DECLS

#define PHILATA_IMAGE_POLICY_ERROR philata_image_policy_error_quark()

typedef enum {
  PHILATA_IMAGE_POLICY_ERROR_INVALID_FORMAT,
  PHILATA_IMAGE_POLICY_ERROR_NO_MATCH
} PhilataImagePolicyError;

GQuark philata_image_policy_error_quark(void);

const gchar *philata_image_format_name(PhilataImageFormat format);
const gchar *philata_image_format_extension(PhilataImageFormat format);
const gchar *philata_image_format_mime_type(PhilataImageFormat format);

gboolean philata_image_format_parse(const gchar *name,
                                        PhilataImageFormat *format,
                                        GError **error);

gboolean philata_image_policy_select_http_format(const PhilataConfig *config,
                                                     const gchar *accept_header,
                                                     PhilataImageFormat *format,
                                                     GError **error);

gboolean philata_image_policy_select_gemini_format(const PhilataConfig *config,
                                                       PhilataImageFormat *format,
                                                       GError **error);

G_END_DECLS

#endif
