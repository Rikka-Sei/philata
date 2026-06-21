#ifndef PHILATA_HTTP_SERVER_H
#define PHILATA_HTTP_SERVER_H

#include <glib.h>

#include "philata/config.h"

G_BEGIN_DECLS

typedef struct _PhilataHttpServer PhilataHttpServer;

typedef struct {
  gchar *filename;
  gchar *content_type;
  GByteArray *data;
} PhilataHttpUpload;

typedef struct {
  const gchar *method;
  const gchar *path;
  GHashTable *form_fields;
  GHashTable *cookies;
  GHashTable *query_params;
  GHashTable *file_fields;
  const gchar *client_ip; /* 客户端 IP 文本，用于速率限制；未知时为 NULL */
  const gchar *if_none_match; /* If-None-Match 请求头，用于条件请求 304；无则 NULL */
  const gchar *accept_language; /* Accept-Language 请求头，用于 i18n locale 协商；无则 NULL */
} PhilataHttpRequest;

typedef struct {
  guint status_code;
  gchar *content_type;
  gchar *body;
  gsize body_length;
  GHashTable *headers;
} PhilataHttpResponse;

gboolean philata_http_dispatch_request(const PhilataConfig *config,
                                           const PhilataHttpRequest *request,
                                           PhilataHttpResponse *response);

PhilataHttpUpload *philata_http_upload_new(const gchar *filename,
                                                   const gchar *content_type,
                                                   const guint8 *data,
                                                   gsize data_len);

void philata_http_upload_free(PhilataHttpUpload *upload);

void philata_http_response_clear(PhilataHttpResponse *response);

PhilataHttpServer *philata_http_server_start(const PhilataConfig *config,
                                                     GError **error);

void philata_http_server_stop(PhilataHttpServer *server);

G_END_DECLS

#endif
