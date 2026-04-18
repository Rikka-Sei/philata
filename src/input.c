#include "philatelist/input.h"

GQuark
philatelist_input_error_quark(void)
{
  return g_quark_from_static_string("philatelist-input-error");
}

gboolean
philatelist_input_normalize(const gchar *raw,
                            gsize max_len,
                            gchar **normalized,
                            GError **error)
{
  gchar *buffer = NULL;
  gsize length = 0;

  g_return_val_if_fail(normalized != NULL, FALSE);

  *normalized = NULL;

  if (raw == NULL || !g_utf8_validate(raw, -1, NULL)) {
    g_set_error(error,
                PHILATELIST_INPUT_ERROR,
                PHILATELIST_INPUT_ERROR_INVALID_UTF8,
                "input must be valid UTF-8");
    return FALSE;
  }

  buffer = g_strdup(raw);
  g_strstrip(buffer);

  if (buffer[0] == '\0') {
    g_set_error(error,
                PHILATELIST_INPUT_ERROR,
                PHILATELIST_INPUT_ERROR_EMPTY,
                "input must not be empty");
    g_free(buffer);
    return FALSE;
  }

  length = strlen(buffer);
  if (max_len > 0 && length > max_len) {
    g_set_error(error,
                PHILATELIST_INPUT_ERROR,
                PHILATELIST_INPUT_ERROR_TOO_LONG,
                "input exceeds maximum length");
    g_free(buffer);
    return FALSE;
  }

  *normalized = buffer;
  return TRUE;
}

gboolean
philatelist_input_parse_uint64(const gchar *raw,
                               guint64 *value,
                               GError **error)
{
  gchar *normalized = NULL;
  guint64 parsed = 0;
  gchar *endptr = NULL;

  g_return_val_if_fail(value != NULL, FALSE);

  if (!philatelist_input_normalize(raw, 32, &normalized, error)) {
    return FALSE;
  }

  for (const gchar *cursor = normalized; *cursor != '\0'; cursor++) {
    if (!g_ascii_isdigit(*cursor)) {
      g_set_error(error,
                  PHILATELIST_INPUT_ERROR,
                  PHILATELIST_INPUT_ERROR_INVALID_INTEGER,
                  "input must be an unsigned integer");
      g_free(normalized);
      return FALSE;
    }
  }

  parsed = g_ascii_strtoull(normalized, &endptr, 10);
  if (endptr == normalized || *endptr != '\0') {
    g_set_error(error,
                PHILATELIST_INPUT_ERROR,
                PHILATELIST_INPUT_ERROR_INVALID_INTEGER,
                "input must be an unsigned integer");
    g_free(normalized);
    return FALSE;
  }

  *value = parsed;
  g_free(normalized);
  return TRUE;
}
