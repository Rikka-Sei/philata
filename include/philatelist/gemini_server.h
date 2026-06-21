#ifndef PHILATELIST_GEMINI_SERVER_H
#define PHILATELIST_GEMINI_SERVER_H

#include <glib.h>

#include "philatelist/config.h"

G_BEGIN_DECLS

#define PHILATELIST_GEMINI_ERROR philatelist_gemini_error_quark()

typedef enum {
  PHILATELIST_GEMINI_ERROR_INVALID_URI,
  PHILATELIST_GEMINI_ERROR_INVALID_SCHEME,
  PHILATELIST_GEMINI_ERROR_IO,
  PHILATELIST_GEMINI_ERROR_TLS
} PhilatelistGeminiError;

typedef struct _PhilatelistGeminiServer PhilatelistGeminiServer;

typedef struct {
  guint status_code;
  gchar *meta;
  gchar *body;
  gsize body_length;  /* body 字节数；为 0 时按文本用 strlen(body)（gemtext 兼容） */
} PhilatelistGeminiResponse;

GQuark philatelist_gemini_error_quark(void);

gboolean philatelist_gemini_parse_request(const gchar *request_line,
                                          gchar **path,
                                          GError **error);

gboolean philatelist_gemini_parse_search_query(const gchar *path,
                                               gchar **query,
                                               GError **error);

gboolean philatelist_gemini_dispatch_path(const PhilatelistConfig *config,
                                          const gchar *path,
                                          PhilatelistGeminiResponse *response);

void philatelist_gemini_response_clear(PhilatelistGeminiResponse *response);

PhilatelistGeminiServer *philatelist_gemini_server_start(const PhilatelistConfig *config,
                                                         GError **error);

void philatelist_gemini_server_stop(PhilatelistGeminiServer *server);

G_END_DECLS

#endif
