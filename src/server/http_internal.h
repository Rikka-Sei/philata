#ifndef PHILATELIST_HTTP_INTERNAL_H
#define PHILATELIST_HTTP_INTERNAL_H

#include <microhttpd.h>
#include "philatelist/http_server.h"

void set_html_response(PhilatelistHttpResponse *r, guint code, gchar *body);
void set_binary_response(PhilatelistHttpResponse *r, guint code, const gchar *content_type, guint8 *data, gsize data_len);
void set_redirect_response(PhilatelistHttpResponse *r, guint code, const gchar *loc);
void set_response_header(PhilatelistHttpResponse *r, const gchar *name, const gchar *value);
/* 生成会话 Set-Cookie 值，按 config->cookie_secure 决定是否附加 Secure 标志（§6）。
 * name=philatelist_session。is_clear 为 TRUE 时写空值 + Max-Age=0 用于登出。 */
gchar *build_session_cookie_value(const PhilatelistConfig *c, const gchar *token, gboolean is_clear);
const gchar *request_query_value(const PhilatelistHttpRequest *req, const gchar *name);
const gchar *request_cookie_value(const PhilatelistHttpRequest *req, const gchar *name);
gchar *request_form_value(const PhilatelistHttpRequest *req, const gchar *name);
PhilatelistHttpUpload *request_file_value(const PhilatelistHttpRequest *req, const gchar *name);
GPtrArray *request_file_values(const PhilatelistHttpRequest *req, const gchar *name);
gboolean request_checkbox_enabled(const PhilatelistHttpRequest *req, const gchar *name);
gboolean request_session_username(const PhilatelistConfig *c, const PhilatelistHttpRequest *q, gchar **user);
gboolean request_authenticated_admin(const PhilatelistConfig *c, const PhilatelistHttpRequest *q, gchar **user, gchar **csrf);
gboolean request_csrf_token_matches_session(const PhilatelistHttpRequest *q, const gchar *session_cookie);

void philatelist_handler_homepage(const PhilatelistConfig *c, PhilatelistHttpResponse *r);
void philatelist_handler_collections(const PhilatelistConfig *c, PhilatelistHttpResponse *r);
void philatelist_handler_search(const PhilatelistConfig *c, const PhilatelistHttpRequest *q, PhilatelistHttpResponse *r);
void philatelist_handler_tags(const PhilatelistConfig *c, PhilatelistHttpResponse *r);
void philatelist_handler_tag_detail(const PhilatelistConfig *c, const PhilatelistHttpRequest *q, PhilatelistHttpResponse *r);
void philatelist_handler_collection_detail(const PhilatelistConfig *c, const PhilatelistHttpRequest *q, PhilatelistHttpResponse *r);
void philatelist_handler_stamp_detail(const PhilatelistConfig *c, const PhilatelistHttpRequest *q, PhilatelistHttpResponse *r);
void philatelist_handler_share_view(const PhilatelistConfig *c, const PhilatelistHttpRequest *q, PhilatelistHttpResponse *r);
void philatelist_handler_media(const PhilatelistConfig *c, const PhilatelistHttpRequest *q, PhilatelistHttpResponse *r);
void philatelist_handler_stamp_comment_post(const PhilatelistConfig *c, const PhilatelistHttpRequest *q, PhilatelistHttpResponse *r, const gchar *id_text);
void philatelist_handler_admin_comments(const PhilatelistConfig *c, const PhilatelistHttpRequest *q, PhilatelistHttpResponse *r);
void philatelist_handler_admin_comment_moderate_post(const PhilatelistConfig *c, const PhilatelistHttpRequest *q, PhilatelistHttpResponse *r, const gchar *id_text);

void philatelist_handler_admin_login_get(const PhilatelistConfig *c, PhilatelistHttpResponse *r);
void philatelist_handler_admin_dashboard(const PhilatelistConfig *c, const PhilatelistHttpRequest *q, PhilatelistHttpResponse *r, const gchar *user);
void philatelist_handler_admin_collection_new(const PhilatelistConfig *c, const PhilatelistHttpRequest *q, PhilatelistHttpResponse *r);
void philatelist_handler_admin_collection_edit(const PhilatelistConfig *c, const PhilatelistHttpRequest *q, PhilatelistHttpResponse *r, const gchar *slug);
void philatelist_handler_admin_collection_history(const PhilatelistConfig *c, const PhilatelistHttpRequest *q, PhilatelistHttpResponse *r, const gchar *slug);
void philatelist_handler_admin_share_new(const PhilatelistConfig *c, const PhilatelistHttpRequest *q, PhilatelistHttpResponse *r, const gchar *slug);
void philatelist_handler_admin_stamp_new(const PhilatelistConfig *c, const PhilatelistHttpRequest *q, PhilatelistHttpResponse *r, const gchar *slug);
void philatelist_handler_admin_tag_new(const PhilatelistConfig *c, const PhilatelistHttpRequest *q, PhilatelistHttpResponse *r, const gchar *id_text);
void philatelist_handler_admin_backup_get(const PhilatelistConfig *c, const PhilatelistHttpRequest *q, PhilatelistHttpResponse *r);

void philatelist_handler_admin_login_post(const PhilatelistConfig *c, const PhilatelistHttpRequest *q, PhilatelistHttpResponse *r);
void philatelist_handler_share_post(const PhilatelistConfig *c, const PhilatelistHttpRequest *q, PhilatelistHttpResponse *r);
void philatelist_handler_admin_collection_create_post(const PhilatelistConfig *c, const PhilatelistHttpRequest *q, PhilatelistHttpResponse *r, const gchar *csrf);
void philatelist_handler_admin_backup_post(const PhilatelistConfig *c, const PhilatelistHttpRequest *q, PhilatelistHttpResponse *r, const gchar *csrf);

typedef struct {
  GHashTable *form_fields;
  GHashTable *query_params;
  GHashTable *file_fields;
  struct MHD_PostProcessor *post_processor;
  gboolean skip_post_processing;
  gboolean request_body_limit_exceeded;
  gboolean upload_limit_exceeded;
  gsize request_body_limit;
  gsize request_body_size;
  gsize form_field_limit;
  gsize upload_file_limit;
  guint multipart_file_count_limit;
  guint multipart_file_count;
} HttpConnectionState;

#endif
