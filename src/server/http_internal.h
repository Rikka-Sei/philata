#ifndef PHILATA_HTTP_INTERNAL_H
#define PHILATA_HTTP_INTERNAL_H

#include <microhttpd.h>
#include "philata/http_server.h"

void set_html_response(PhilataHttpResponse *r, guint code, gchar *body);
void set_binary_response(PhilataHttpResponse *r, guint code, const gchar *content_type, guint8 *data, gsize data_len);
void set_redirect_response(PhilataHttpResponse *r, guint code, const gchar *loc);
void set_response_header(PhilataHttpResponse *r, const gchar *name, const gchar *value);
/* 生成会话 Set-Cookie 值，按 config->cookie_secure 决定是否附加 Secure 标志（§6）。
 * name=philata_session。is_clear 为 TRUE 时写空值 + Max-Age=0 用于登出。 */
gchar *build_session_cookie_value(const PhilataConfig *c, const gchar *token, gboolean is_clear);
const gchar *request_query_value(const PhilataHttpRequest *req, const gchar *name);
const gchar *request_cookie_value(const PhilataHttpRequest *req, const gchar *name);
gchar *request_form_value(const PhilataHttpRequest *req, const gchar *name);
PhilataHttpUpload *request_file_value(const PhilataHttpRequest *req, const gchar *name);
GPtrArray *request_file_values(const PhilataHttpRequest *req, const gchar *name);
gboolean request_checkbox_enabled(const PhilataHttpRequest *req, const gchar *name);
gboolean request_session_username(const PhilataConfig *c, const PhilataHttpRequest *q, gchar **user);
gboolean request_authenticated_admin(const PhilataConfig *c, const PhilataHttpRequest *q, gchar **user, gchar **csrf);
gboolean request_csrf_token_matches_session(const PhilataHttpRequest *q, const gchar *session_cookie);

void philata_handler_homepage(const PhilataConfig *c, PhilataHttpResponse *r);
void philata_handler_collections(const PhilataConfig *c, PhilataHttpResponse *r);
void philata_handler_search(const PhilataConfig *c, const PhilataHttpRequest *q, PhilataHttpResponse *r);
void philata_handler_tags(const PhilataConfig *c, PhilataHttpResponse *r);
void philata_handler_tag_detail(const PhilataConfig *c, const PhilataHttpRequest *q, PhilataHttpResponse *r);
void philata_handler_collection_detail(const PhilataConfig *c, const PhilataHttpRequest *q, PhilataHttpResponse *r);
void philata_handler_stamp_detail(const PhilataConfig *c, const PhilataHttpRequest *q, PhilataHttpResponse *r);
void philata_handler_share_view(const PhilataConfig *c, const PhilataHttpRequest *q, PhilataHttpResponse *r);
void philata_handler_media(const PhilataConfig *c, const PhilataHttpRequest *q, PhilataHttpResponse *r);
void philata_handler_stamp_comment_post(const PhilataConfig *c, const PhilataHttpRequest *q, PhilataHttpResponse *r, const gchar *id_text);
void philata_handler_admin_comments(const PhilataConfig *c, const PhilataHttpRequest *q, PhilataHttpResponse *r);
void philata_handler_admin_comment_moderate_post(const PhilataConfig *c, const PhilataHttpRequest *q, PhilataHttpResponse *r, const gchar *id_text);

void philata_handler_admin_login_get(const PhilataConfig *c, PhilataHttpResponse *r);
void philata_handler_admin_dashboard(const PhilataConfig *c, const PhilataHttpRequest *q, PhilataHttpResponse *r, const gchar *user);
void philata_handler_admin_collection_new(const PhilataConfig *c, const PhilataHttpRequest *q, PhilataHttpResponse *r);
void philata_handler_admin_collection_edit(const PhilataConfig *c, const PhilataHttpRequest *q, PhilataHttpResponse *r, const gchar *slug);
void philata_handler_admin_collection_history(const PhilataConfig *c, const PhilataHttpRequest *q, PhilataHttpResponse *r, const gchar *slug);
void philata_handler_admin_share_new(const PhilataConfig *c, const PhilataHttpRequest *q, PhilataHttpResponse *r, const gchar *slug);
void philata_handler_admin_stamp_new(const PhilataConfig *c, const PhilataHttpRequest *q, PhilataHttpResponse *r, const gchar *slug);
void philata_handler_admin_tag_new(const PhilataConfig *c, const PhilataHttpRequest *q, PhilataHttpResponse *r, const gchar *id_text);
void philata_handler_admin_backup_get(const PhilataConfig *c, const PhilataHttpRequest *q, PhilataHttpResponse *r);

void philata_handler_admin_login_post(const PhilataConfig *c, const PhilataHttpRequest *q, PhilataHttpResponse *r);
void philata_handler_share_post(const PhilataConfig *c, const PhilataHttpRequest *q, PhilataHttpResponse *r);
void philata_handler_admin_collection_create_post(const PhilataConfig *c, const PhilataHttpRequest *q, PhilataHttpResponse *r, const gchar *csrf);
void philata_handler_admin_backup_post(const PhilataConfig *c, const PhilataHttpRequest *q, PhilataHttpResponse *r, const gchar *csrf);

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
