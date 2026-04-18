#include "philatelist/image_policy.h"

static gboolean
accepts_format_with_mode(const gchar *accept_header,
                         PhilatelistImageFormat format,
                         guint mode)
{
  const gchar *mime = philatelist_image_format_mime_type(format);

  if (accept_header == NULL || accept_header[0] == '\0') {
    return TRUE;
  }

  switch (mode) {
    case 0:
      return g_strrstr(accept_header, mime) != NULL;
    case 1:
      return g_strrstr(accept_header, "image/*") != NULL;
    case 2:
      return g_strrstr(accept_header, "*/*") != NULL;
    default:
      return FALSE;
  }
}

GQuark
philatelist_image_policy_error_quark(void)
{
  return g_quark_from_static_string("philatelist-image-policy-error");
}

const gchar *
philatelist_image_format_name(PhilatelistImageFormat format)
{
  switch (format) {
    case PHILATELIST_IMAGE_FORMAT_JPEG:
      return "jpg";
    case PHILATELIST_IMAGE_FORMAT_PNG:
      return "png";
    case PHILATELIST_IMAGE_FORMAT_WEBP:
      return "webp";
    default:
      return "unknown";
  }
}

const gchar *
philatelist_image_format_extension(PhilatelistImageFormat format)
{
  return philatelist_image_format_name(format);
}

const gchar *
philatelist_image_format_mime_type(PhilatelistImageFormat format)
{
  switch (format) {
    case PHILATELIST_IMAGE_FORMAT_JPEG:
      return "image/jpeg";
    case PHILATELIST_IMAGE_FORMAT_PNG:
      return "image/png";
    case PHILATELIST_IMAGE_FORMAT_WEBP:
      return "image/webp";
    default:
      return "application/octet-stream";
  }
}

gboolean
philatelist_image_format_parse(const gchar *name,
                               PhilatelistImageFormat *format,
                               GError **error)
{
  g_return_val_if_fail(format != NULL, FALSE);

  if (g_strcmp0(name, "jpg") == 0 || g_strcmp0(name, "jpeg") == 0) {
    *format = PHILATELIST_IMAGE_FORMAT_JPEG;
    return TRUE;
  }

  if (g_strcmp0(name, "png") == 0) {
    *format = PHILATELIST_IMAGE_FORMAT_PNG;
    return TRUE;
  }

  if (g_strcmp0(name, "webp") == 0) {
    *format = PHILATELIST_IMAGE_FORMAT_WEBP;
    return TRUE;
  }

  g_set_error(error,
              PHILATELIST_IMAGE_POLICY_ERROR,
              PHILATELIST_IMAGE_POLICY_ERROR_INVALID_FORMAT,
              "unsupported image format: %s",
              name != NULL ? name : "(null)");
  return FALSE;
}

gboolean
philatelist_image_policy_select_http_format(const PhilatelistConfig *config,
                                            const gchar *accept_header,
                                            PhilatelistImageFormat *format,
                                            GError **error)
{
  g_return_val_if_fail(config != NULL, FALSE);
  g_return_val_if_fail(format != NULL, FALSE);

  if (config->http_thumbnail_formats == NULL || config->http_thumbnail_formats->len == 0) {
    g_set_error(error,
                PHILATELIST_IMAGE_POLICY_ERROR,
                PHILATELIST_IMAGE_POLICY_ERROR_NO_MATCH,
                "no HTTP thumbnail formats configured");
    return FALSE;
  }

  for (guint mode = 0; mode < 3; mode++) {
    for (guint i = 0; i < config->http_thumbnail_formats->len; i++) {
      PhilatelistImageFormat candidate = g_array_index(config->http_thumbnail_formats, PhilatelistImageFormat, i);

      if (accepts_format_with_mode(accept_header, candidate, mode)) {
        *format = candidate;
        return TRUE;
      }
    }
  }

  g_set_error(error,
              PHILATELIST_IMAGE_POLICY_ERROR,
              PHILATELIST_IMAGE_POLICY_ERROR_NO_MATCH,
              "no configured HTTP thumbnail format matches Accept header");
  return FALSE;
}

gboolean
philatelist_image_policy_select_gemini_format(const PhilatelistConfig *config,
                                              PhilatelistImageFormat *format,
                                              GError **error)
{
  g_return_val_if_fail(config != NULL, FALSE);
  g_return_val_if_fail(format != NULL, FALSE);

  if (config->gemini_thumbnail_formats == NULL || config->gemini_thumbnail_formats->len == 0) {
    g_set_error(error,
                PHILATELIST_IMAGE_POLICY_ERROR,
                PHILATELIST_IMAGE_POLICY_ERROR_NO_MATCH,
                "no Gemini thumbnail formats configured");
    return FALSE;
  }

  *format = g_array_index(config->gemini_thumbnail_formats, PhilatelistImageFormat, 0);
  return TRUE;
}
