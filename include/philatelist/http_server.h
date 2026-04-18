#ifndef PHILATELIST_HTTP_SERVER_H
#define PHILATELIST_HTTP_SERVER_H

#include <glib.h>

#include "philatelist/config.h"

G_BEGIN_DECLS

typedef struct _PhilatelistHttpServer PhilatelistHttpServer;

typedef struct {
  guint status_code;
  gchar *content_type;
  gchar *body;
} PhilatelistHttpResponse;

gboolean philatelist_http_dispatch_request(const gchar *method,
                                           const gchar *path,
                                           PhilatelistHttpResponse *response);

void philatelist_http_response_clear(PhilatelistHttpResponse *response);

PhilatelistHttpServer *philatelist_http_server_start(const PhilatelistConfig *config,
                                                     GError **error);

void philatelist_http_server_stop(PhilatelistHttpServer *server);

G_END_DECLS

#endif
