#ifndef PHILATELIST_HTTP_INTERNAL_H
#define PHILATELIST_HTTP_INTERNAL_H

#include <microhttpd.h>
#include "philatelist/http_server.h"

void set_html_response(PhilatelistHttpResponse *r, guint code, gchar *body);
const gchar *request_query_value(const PhilatelistHttpRequest *req, const gchar *name);

void philatelist_handler_homepage(const PhilatelistConfig *c, PhilatelistHttpResponse *r);
void philatelist_handler_collections(const PhilatelistConfig *c, PhilatelistHttpResponse *r);
void philatelist_handler_search(const PhilatelistConfig *c, const PhilatelistHttpRequest *q, PhilatelistHttpResponse *r);
void philatelist_handler_tags(const PhilatelistConfig *c, PhilatelistHttpResponse *r);
void philatelist_handler_tag_detail(const PhilatelistConfig *c, const PhilatelistHttpRequest *q, PhilatelistHttpResponse *r);
void philatelist_handler_collection_detail(const PhilatelistConfig *c, const PhilatelistHttpRequest *q, PhilatelistHttpResponse *r);
void philatelist_handler_stamp_detail(const PhilatelistConfig *c, const PhilatelistHttpRequest *q, PhilatelistHttpResponse *r);
void philatelist_handler_share_view(const PhilatelistConfig *c, const PhilatelistHttpRequest *q, PhilatelistHttpResponse *r);

typedef struct {
  GHashTable *form_fields;
  GHashTable *query_params;
  GHashTable *file_fields;
  struct MHD_PostProcessor *post_processor;
} HttpConnectionState;

#endif
