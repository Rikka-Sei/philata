#ifndef PHILATA_GEMINI_SERVER_H
#define PHILATA_GEMINI_SERVER_H

#include <glib.h>

#include "philata/config.h"

G_BEGIN_DECLS

#define PHILATA_GEMINI_ERROR philata_gemini_error_quark()

typedef enum {
  PHILATA_GEMINI_ERROR_INVALID_URI,
  PHILATA_GEMINI_ERROR_INVALID_SCHEME,
  PHILATA_GEMINI_ERROR_IO,
  PHILATA_GEMINI_ERROR_TLS
} PhilataGeminiError;

typedef struct _PhilataGeminiServer PhilataGeminiServer;

typedef struct {
  guint status_code;
  gchar *meta;
  gchar *body;
  gsize body_length;  /* body 字节数；为 0 时按文本用 strlen(body)（gemtext 兼容） */
} PhilataGeminiResponse;

GQuark philata_gemini_error_quark(void);

gboolean philata_gemini_parse_request(const gchar *request_line,
                                          gchar **path,
                                          GError **error);

gboolean philata_gemini_parse_search_query(const gchar *path,
                                               gchar **query,
                                               GError **error);

gboolean philata_gemini_dispatch_path(const PhilataConfig *config,
                                          const gchar *path,
                                          PhilataGeminiResponse *response);

void philata_gemini_response_clear(PhilataGeminiResponse *response);

PhilataGeminiServer *philata_gemini_server_start(const PhilataConfig *config,
                                                         GError **error);

void philata_gemini_server_stop(PhilataGeminiServer *server);

G_END_DECLS

#endif
