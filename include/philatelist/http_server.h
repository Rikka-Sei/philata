#ifndef PHILATELIST_HTTP_SERVER_H
#define PHILATELIST_HTTP_SERVER_H

#include <glib.h>

#include "philatelist/config.h"

G_BEGIN_DECLS

typedef struct _PhilatelistHttpServer PhilatelistHttpServer;

typedef struct {
  gchar *filename;
  gchar *content_type;
  GByteArray *data;
} PhilatelistHttpUpload;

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
} PhilatelistHttpRequest;

typedef struct {
  guint status_code;
  gchar *content_type;
  gchar *body;
  gsize body_length;
  GHashTable *headers;
} PhilatelistHttpResponse;

gboolean philatelist_http_dispatch_request(const PhilatelistConfig *config,
                                           const PhilatelistHttpRequest *request,
                                           PhilatelistHttpResponse *response);

PhilatelistHttpUpload *philatelist_http_upload_new(const gchar *filename,
                                                   const gchar *content_type,
                                                   const guint8 *data,
                                                   gsize data_len);

void philatelist_http_upload_free(PhilatelistHttpUpload *upload);

void philatelist_http_response_clear(PhilatelistHttpResponse *response);

PhilatelistHttpServer *philatelist_http_server_start(const PhilatelistConfig *config,
                                                     GError **error);

void philatelist_http_server_stop(PhilatelistHttpServer *server);

G_END_DECLS

#endif
