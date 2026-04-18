#ifndef PHILATELIST_IMAGE_POLICY_H
#define PHILATELIST_IMAGE_POLICY_H

#include <glib.h>

#include "philatelist/config.h"

G_BEGIN_DECLS

#define PHILATELIST_IMAGE_POLICY_ERROR philatelist_image_policy_error_quark()

typedef enum {
  PHILATELIST_IMAGE_POLICY_ERROR_INVALID_FORMAT,
  PHILATELIST_IMAGE_POLICY_ERROR_NO_MATCH
} PhilatelistImagePolicyError;

GQuark philatelist_image_policy_error_quark(void);

const gchar *philatelist_image_format_name(PhilatelistImageFormat format);
const gchar *philatelist_image_format_extension(PhilatelistImageFormat format);
const gchar *philatelist_image_format_mime_type(PhilatelistImageFormat format);

gboolean philatelist_image_format_parse(const gchar *name,
                                        PhilatelistImageFormat *format,
                                        GError **error);

gboolean philatelist_image_policy_select_http_format(const PhilatelistConfig *config,
                                                     const gchar *accept_header,
                                                     PhilatelistImageFormat *format,
                                                     GError **error);

gboolean philatelist_image_policy_select_gemini_format(const PhilatelistConfig *config,
                                                       PhilatelistImageFormat *format,
                                                       GError **error);

G_END_DECLS

#endif
