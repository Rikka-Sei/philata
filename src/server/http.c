#include "philata/http_server.h"

#include <microhttpd.h>

#include <arpa/inet.h>
#include <netdb.h>
#include <string.h>

#include <glib/gstdio.h>

#include "http_internal.h"
#include "log.h"
#include "philata/auth.h"
#include "philata/collection.h"
#include "philata/input.h"
#include "philata/render.h"
#include "philata/search.h"
#include "philata/share.h"
#include "philata/session.h"
#include "philata/stamp.h"
#include "philata/storage.h"
#include "philata/tag.h"
#include "philata/routes.h"


void philata_handler_homepage(const PhilataConfig *, PhilataHttpResponse *);
void philata_handler_collections(const PhilataConfig *, PhilataHttpResponse *);
void philata_handler_search(const PhilataConfig *, const PhilataHttpRequest *, PhilataHttpResponse *);
void philata_handler_tags(const PhilataConfig *, PhilataHttpResponse *);
void philata_handler_tag_detail(const PhilataConfig *, const PhilataHttpRequest *, PhilataHttpResponse *);
void philata_handler_collection_detail(const PhilataConfig *, const PhilataHttpRequest *, PhilataHttpResponse *);
void philata_handler_stamp_detail(const PhilataConfig *, const PhilataHttpRequest *, PhilataHttpResponse *);
void philata_handler_share_view(const PhilataConfig *, const PhilataHttpRequest *, PhilataHttpResponse *);

void philata_handler_admin_login_get(const PhilataConfig *, PhilataHttpResponse *);
void philata_handler_admin_dashboard(const PhilataConfig *, const PhilataHttpRequest *, PhilataHttpResponse *, const gchar *);
void philata_handler_admin_collection_new(const PhilataConfig *, const PhilataHttpRequest *, PhilataHttpResponse *);
void philata_handler_admin_collection_edit(const PhilataConfig *, const PhilataHttpRequest *, PhilataHttpResponse *, const gchar *);
void philata_handler_admin_collection_history(const PhilataConfig *, const PhilataHttpRequest *, PhilataHttpResponse *, const gchar *);
void philata_handler_admin_share_new(const PhilataConfig *, const PhilataHttpRequest *, PhilataHttpResponse *, const gchar *);
void philata_handler_admin_share_list_get(const PhilataConfig *, const PhilataHttpRequest *, PhilataHttpResponse *, const gchar *);
void philata_handler_admin_share_revoke_post(const PhilataConfig *, const PhilataHttpRequest *, PhilataHttpResponse *, const gchar *, const gchar *, const gchar *);
void philata_handler_admin_stamp_new(const PhilataConfig *, const PhilataHttpRequest *, PhilataHttpResponse *, const gchar *);
void philata_handler_admin_tag_new(const PhilataConfig *, const PhilataHttpRequest *, PhilataHttpResponse *, const gchar *);
void philata_handler_admin_backup_get(const PhilataConfig *, const PhilataHttpRequest *, PhilataHttpResponse *);
void philata_handler_admin_backup_post(const PhilataConfig *, const PhilataHttpRequest *, PhilataHttpResponse *, const gchar *);
void philata_handler_admin_settings_get(const PhilataConfig *, const PhilataHttpRequest *, PhilataHttpResponse *);
void philata_handler_admin_settings_post(const PhilataConfig *, const PhilataHttpRequest *, PhilataHttpResponse *, const gchar *);
void philata_handler_admin_stamp_edit_get(const PhilataConfig *, const PhilataHttpRequest *, PhilataHttpResponse *, gint64);
void philata_handler_admin_stamp_update_post(const PhilataConfig *, const PhilataHttpRequest *, PhilataHttpResponse *, gint64, const gchar *);
void philata_handler_admin_stamp_delete_post(const PhilataConfig *, const PhilataHttpRequest *, PhilataHttpResponse *, gint64, const gchar *);
void philata_handler_admin_stamp_exif_get(const PhilataConfig *, const PhilataHttpRequest *, PhilataHttpResponse *, gint64);
void philata_handler_admin_tag_remove_post(const PhilataConfig *, const PhilataHttpRequest *, PhilataHttpResponse *, gint64, const gchar *);
static gsize
http_limit_default(gsize configured, gsize fallback)
{
  return configured == 0 ? fallback : configured;
}

static guint
http_limit_default_uint(guint configured, guint fallback)
{
  return configured == 0 ? fallback : configured;
}

static gboolean
has_valid_admin_session_cookie(const PhilataConfig *config,
                              struct MHD_Connection *connection)
{
  const gchar *cookie = NULL;
  gchar *username = NULL;
  gchar *session_token = NULL;
  gchar *csrf_token = NULL;
  GError *error = NULL;
  gboolean valid = FALSE;

  if (config == NULL || connection == NULL) {
    return FALSE;
  }

  cookie = MHD_lookup_connection_value(connection, MHD_COOKIE_KIND, "philata_session");
  if (cookie == NULL) {
    return FALSE;
  }

  if (!philata_session_split_cookie_value(cookie, &session_token, &csrf_token, &error)) {
    g_clear_error(&error);
    return FALSE;
  }

  valid = philata_session_validate(config, session_token, &username, &error);
  g_clear_error(&error);
  g_free(username);
  g_free(session_token);
  g_free(csrf_token);

  return valid;
}

static void
set_request_limit_error_response(PhilataHttpResponse *response)
{
  set_html_response(response, 413,
                    philata_render_error_page(413, "请求过大", "请求内容超过系统允许的大小限制"));
}

struct _PhilataHttpServer {
  const PhilataConfig *config;
  struct MHD_Daemon *daemon;
};

static gboolean
resolve_http_bind_address(const gchar *listen,
                         guint port,
                         struct sockaddr *sockaddr,
                         socklen_t *socklen,
                         GError **error)
{
  gchar port_text[16] = { 0 };
  struct addrinfo hints = { 0 };
  struct addrinfo *result = NULL;
  struct addrinfo *iter = NULL;
  int rc;

  g_snprintf(port_text, sizeof(port_text), "%u", port);
  hints.ai_socktype = SOCK_STREAM;
  hints.ai_flags = AI_ADDRCONFIG;
  hints.ai_family = AF_UNSPEC;

  rc = getaddrinfo(listen, port_text, &hints, &result);
  if (rc != 0) {
    g_set_error(error,
                g_quark_from_static_string("philata-http-server-error"),
                1,
                "failed to resolve HTTP listen address %s: %s",
                listen,
                gai_strerror(rc));
    return FALSE;
  }

  for (iter = result; iter != NULL; iter = iter->ai_next) {
    if ((iter->ai_family == AF_INET || iter->ai_family == AF_INET6) &&
        iter->ai_addrlen <= (int) sizeof(struct sockaddr_storage)) {
      memcpy(sockaddr, iter->ai_addr, iter->ai_addrlen);
      *socklen = (socklen_t) iter->ai_addrlen;
      freeaddrinfo(result);
      return TRUE;
    }
  }

  freeaddrinfo(result);
  g_set_error(error,
              g_quark_from_static_string("philata-http-server-error"),
              1,
              "failed to resolve HTTP listen address %s",
              listen);
  return FALSE;
}

static void
connection_state_free(HttpConnectionState *state)
{
  if (state == NULL) {
    return;
  }

  if (state->form_fields != NULL) {
    g_hash_table_unref(state->form_fields);
  }
  if (state->query_params != NULL) {
    g_hash_table_unref(state->query_params);
  }
  if (state->file_fields != NULL) {
    g_hash_table_unref(state->file_fields);
  }

  if (state->post_processor != NULL) {
    MHD_destroy_post_processor(state->post_processor);
  }

  g_free(state);
}

void
set_html_response(PhilataHttpResponse *response,
                  guint status_code,
                  gchar *body)
{
  response->status_code = status_code;
  response->content_type = g_strdup("text/html; charset=utf-8");
  response->body = body;
}

void
set_binary_response(PhilataHttpResponse *response,
                    guint status_code,
                    const gchar *content_type,
                    guint8 *data,
                    gsize data_len)
{
  response->status_code = status_code;
  response->content_type = g_strdup(content_type);
  response->body = (gchar *) data;
  response->body_length = data_len;
}

void
set_redirect_response(PhilataHttpResponse *response,
                      guint status_code,
                      const gchar *location)
{
  response->status_code = status_code;
  response->content_type = g_strdup("text/plain; charset=utf-8");
  response->body = g_strdup("");
  if (response->headers == NULL) {
    response->headers = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, g_free);
  }
  g_hash_table_replace(response->headers, g_strdup("Location"), g_strdup(location));
}

void
set_response_header(PhilataHttpResponse *response,
                    const gchar *name,
                    const gchar *value)
{
  if (response->headers == NULL) {
    response->headers = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, g_free);
  }

  g_hash_table_replace(response->headers, g_strdup(name), g_strdup(value));
}

gchar *
build_session_cookie_value(const PhilataConfig *config,
                           const gchar *token,
                           gboolean is_clear)
{
  const gchar *secure_flag = (config != NULL && config->cookie_secure) ? "; Secure" : "";

  if (is_clear) {
    return g_strdup_printf("philata_session=; HttpOnly; Path=/; SameSite=Lax; Max-Age=0%s",
                           secure_flag);
  }
  /* Max-Age 与会话表 TTL 由同一配置 session_ttl_sec 驱动，保证 cookie 与会话同步过期（§3.2）。 */
  {
    guint ttl = (config != NULL && config->session_ttl_sec > 0) ? config->session_ttl_sec : 86400;
    return g_strdup_printf("philata_session=%s; HttpOnly; Path=/; SameSite=Lax; Max-Age=%u%s",
                           token != NULL ? token : "", ttl, secure_flag);
  }
}

static enum MHD_Result
collect_post_field(void *cls,
                   enum MHD_ValueKind kind,
                   const char *key,
                   const char *filename,
                   const char *content_type,
                   const char *transfer_encoding,
                   const char *data,
                   uint64_t off,
                   size_t size)
{
  HttpConnectionState *state = cls;
  gchar *existing = NULL;
  gchar *chunk = NULL;
  gchar *combined = NULL;
  gsize existing_length = 0;
  PhilataHttpUpload *upload = NULL;

  (void) kind;
  (void) transfer_encoding;

  if (key == NULL || size == 0) {
    return MHD_YES;
  }

  if (state->upload_limit_exceeded || state->request_body_limit_exceeded) {
    return MHD_YES;
  }

  if (filename != NULL && filename[0] != '\0') {
    /* 同名字段下每个文件存为列表中的一个 upload，支持多文件批量上传（§4）。
     * off == 0 标志一个新文件 part 的开始（MHD 对每个文件的偏移从 0 计）。 */
    GPtrArray *uploads = g_hash_table_lookup(state->file_fields, key);

    if (uploads == NULL) {
      uploads = g_ptr_array_new_with_free_func((GDestroyNotify) philata_http_upload_free);
      g_hash_table_replace(state->file_fields, g_strdup(key), uploads);
    }

    if (off == 0) {
      state->multipart_file_count += 1;
      if (state->multipart_file_count > state->multipart_file_count_limit) {
        state->upload_limit_exceeded = TRUE;
        return MHD_YES;
      }
      g_ptr_array_add(uploads, philata_http_upload_new(filename, content_type, NULL, 0));
    }

    if (uploads->len == 0) {
      return MHD_YES;
    }
    upload = g_ptr_array_index(uploads, uploads->len - 1);

    if (state->upload_file_limit > 0 &&
        upload->data->len + size > state->upload_file_limit) {
      state->upload_limit_exceeded = TRUE;
      return MHD_YES;
    }

    g_byte_array_append(upload->data, (const guint8 *) data, size);
    return MHD_YES;
  }

  existing = g_hash_table_lookup(state->form_fields, key);
  existing_length = existing != NULL ? strlen(existing) : 0;

  if (state->form_field_limit > 0 && existing_length + size > state->form_field_limit) {
    state->upload_limit_exceeded = TRUE;
    return MHD_YES;
  }

  chunk = g_strndup(data, size);
  combined = existing != NULL ? g_strconcat(existing, chunk, NULL) : g_strdup(chunk);
  g_hash_table_replace(state->form_fields, g_strdup(key), combined);
  g_free(chunk);

  return MHD_YES;
}

static enum MHD_Result
collect_query_param(void *cls,
                    enum MHD_ValueKind kind,
                    const char *key,
                    const char *value)
{
  HttpConnectionState *state = cls;

  (void) kind;

  if (key == NULL || value == NULL) {
    return MHD_YES;
  }

  g_hash_table_replace(state->query_params, g_strdup(key), g_strdup(value));
  return MHD_YES;
}

static enum MHD_Result
handle_http_request(void *cls,
                    struct MHD_Connection *connection,
                    const char *url,
                    const char *method,
                    const char *version,
                    const char *upload_data,
                    size_t *upload_data_size,
                    void **connection_cls)
{
  PhilataHttpServer *server = cls;
  HttpConnectionState *state = *connection_cls;
  PhilataHttpRequest request = { 0 };
  PhilataHttpResponse response = { 0 };
  struct MHD_Response *mhd_response = NULL;
  enum MHD_Result result = MHD_NO;
  const gchar *cookie_value = NULL;
  GHashTableIter iter;
  gpointer header_name = NULL;
  gpointer header_value = NULL;
  char client_ip_buf[INET6_ADDRSTRLEN];

  (void) version;

  if (state == NULL) {
    state = g_new0(HttpConnectionState, 1);
    state->form_fields = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, g_free);
    state->query_params = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, g_free);
    state->file_fields = g_hash_table_new_full(g_str_hash,
                                               g_str_equal,
                                               g_free,
                                               (GDestroyNotify) g_ptr_array_unref);
    state->request_body_limit = http_limit_default((server->config != NULL)
                                                  ? server->config->limits.request_body_bytes
                                                  : 0,
                                                  PHILATA_DEFAULT_REQUEST_BODY_BYTES);
    state->form_field_limit = http_limit_default((server->config != NULL)
                                                 ? server->config->limits.form_field_bytes
                                                 : 0,
                                                 PHILATA_DEFAULT_FORM_FIELD_BYTES);
    state->upload_file_limit = http_limit_default((server->config != NULL)
                                                  ? server->config->limits.upload_file_bytes
                                                  : 0,
                                                  PHILATA_DEFAULT_UPLOAD_FILE_BYTES);
    state->multipart_file_count_limit = http_limit_default_uint((server->config != NULL)
                                                              ? server->config->limits.multipart_file_count
                                                              : 0,
                                                              PHILATA_DEFAULT_MULTIPART_FILE_COUNT);
    state->multipart_file_count = 0;
    MHD_get_connection_values(connection, MHD_GET_ARGUMENT_KIND, &collect_query_param, state);
    state->skip_post_processing = g_strcmp0(method, "POST") == 0 &&
                                   philata_route_requires_admin_session_for_post(method, url) &&
                                   !has_valid_admin_session_cookie(server->config, connection);
    if (g_strcmp0(method, "POST") == 0 && !state->skip_post_processing) {
      state->post_processor = MHD_create_post_processor(connection,
                                                        64 * 1024,
                                                        &collect_post_field,
                                                        state);
    }
    *connection_cls = state;
    return MHD_YES;
  }

  if (g_strcmp0(method, "POST") == 0 && *upload_data_size != 0) {
    if (state->request_body_limit > 0) {
      state->request_body_size += *upload_data_size;
      if (state->request_body_size > state->request_body_limit) {
        state->request_body_limit_exceeded = TRUE;
      }
    }

    if (state->post_processor != NULL && !state->request_body_limit_exceeded) {
      MHD_post_process(state->post_processor, upload_data, *upload_data_size);
    }
    *upload_data_size = 0;
    return MHD_YES;
  }

  request.method = method;
  request.path = url;
  request.form_fields = state->form_fields;
  request.cookies = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, g_free);
  request.query_params = state->query_params;
  request.file_fields = state->file_fields;

  {
    const union MHD_ConnectionInfo *conn_info =
      MHD_get_connection_info(connection, MHD_CONNECTION_INFO_CLIENT_ADDRESS);

    client_ip_buf[0] = '\0';
    if (conn_info != NULL && conn_info->client_addr != NULL) {
      const struct sockaddr *addr = conn_info->client_addr;
      if (addr->sa_family == AF_INET) {
        inet_ntop(AF_INET, &((const struct sockaddr_in *) addr)->sin_addr,
                  client_ip_buf, sizeof(client_ip_buf));
      } else if (addr->sa_family == AF_INET6) {
        inet_ntop(AF_INET6, &((const struct sockaddr_in6 *) addr)->sin6_addr,
                  client_ip_buf, sizeof(client_ip_buf));
      }
    }
  }
  request.client_ip = client_ip_buf[0] != '\0' ? client_ip_buf : NULL;
  request.if_none_match = MHD_lookup_connection_value(connection, MHD_HEADER_KIND, "If-None-Match");
  request.accept_language = MHD_lookup_connection_value(connection, MHD_HEADER_KIND, "Accept-Language");

  cookie_value = MHD_lookup_connection_value(connection, MHD_COOKIE_KIND, "philata_session");
  if (cookie_value != NULL) {
    g_hash_table_replace(request.cookies,
                         g_strdup("philata_session"),
                         g_strdup(cookie_value));
  }

  if (state->request_body_limit_exceeded || state->upload_limit_exceeded) {
    set_request_limit_error_response(&response);
  } else if (!philata_http_dispatch_request(server->config, &request, &response)) {
    g_hash_table_unref(request.cookies);
    connection_state_free(state);
    *connection_cls = NULL;
    return MHD_NO;
  }

  mhd_response = MHD_create_response_from_buffer(response.body_length > 0
                                                   ? response.body_length
                                                   : (response.body != NULL ? strlen(response.body) : 0),
                                                 response.body,
                                                 MHD_RESPMEM_MUST_COPY);
  if (mhd_response == NULL) {
    g_hash_table_unref(request.cookies);
    philata_http_response_clear(&response);
    connection_state_free(state);
    *connection_cls = NULL;
    return MHD_NO;
  }

  MHD_add_response_header(mhd_response, "Content-Type", response.content_type);
  if (response.headers != NULL) {
    g_hash_table_iter_init(&iter, response.headers);
    while (g_hash_table_iter_next(&iter, &header_name, &header_value)) {
      MHD_add_response_header(mhd_response, header_name, header_value);
    }
  }

  result = MHD_queue_response(connection, response.status_code, mhd_response);
  MHD_destroy_response(mhd_response);
  g_hash_table_unref(request.cookies);
  philata_http_response_clear(&response);
  connection_state_free(state);
  *connection_cls = NULL;
  return result;
}

gchar *
request_form_value(const PhilataHttpRequest *request,
                   const gchar *key)
{
  const gchar *value = NULL;

  if (request->form_fields == NULL) {
    return NULL;
  }

  value = g_hash_table_lookup(request->form_fields, key);
  return value != NULL ? g_strdup(value) : NULL;
}

const gchar *
request_cookie_value(const PhilataHttpRequest *request,
                     const gchar *key)
{
  const gchar *cookie_value = NULL;
  const gchar *separator = NULL;

  if (request->cookies == NULL) {
    return NULL;
  }

  cookie_value = g_hash_table_lookup(request->cookies, key);
  if (g_strcmp0(key, "philata_session") != 0 || cookie_value == NULL) {
    return cookie_value;
  }

  separator = strchr(cookie_value, '.');
  return separator != NULL && separator[1] != '\0' ? separator + 1 : NULL;
}

static const gchar *
request_raw_cookie_value(const PhilataHttpRequest *request,
                         const gchar *key)
{
  if (request->cookies == NULL) {
    return NULL;
  }

  return g_hash_table_lookup(request->cookies, key);
}

const gchar *
request_query_value(const PhilataHttpRequest *request,
                    const gchar *key)
{
  if (request->query_params == NULL) {
    return NULL;
  }

  return g_hash_table_lookup(request->query_params, key);
}

GPtrArray *
request_file_values(const PhilataHttpRequest *request,
                    const gchar *key)
{
  if (request->file_fields == NULL) {
    return NULL;
  }
  return g_hash_table_lookup(request->file_fields, key);
}

PhilataHttpUpload *
request_file_value(const PhilataHttpRequest *request,
                   const gchar *key)
{
  GPtrArray *uploads = request_file_values(request, key);

  if (uploads == NULL || uploads->len == 0) {
    return NULL;
  }
  return g_ptr_array_index(uploads, 0);
}

/* 从上传文件名导出邮票标题：去目录与扩展名（批量上传时每图一标题）。 */
static gchar *
filename_to_title(const gchar *filename)
{
  gchar *base = NULL;
  gchar *dot = NULL;

  if (filename == NULL || filename[0] == '\0') {
    return NULL;
  }
  base = g_path_get_basename(filename);
  dot = strrchr(base, '.');
  if (dot != NULL && dot != base) {
    *dot = '\0';
  }
  return base;
}

gboolean
request_checkbox_enabled(const PhilataHttpRequest *request,
                         const gchar *key)
{
  const gchar *value = NULL;

  if (request->form_fields == NULL) {
    return FALSE;
  }

  value = g_hash_table_lookup(request->form_fields, key);
  return value != NULL &&
         (g_strcmp0(value, "1") == 0 ||
          g_strcmp0(value, "true") == 0 ||
          g_strcmp0(value, "on") == 0);
}

gboolean
request_session_username(const PhilataConfig *config,
                         const PhilataHttpRequest *request,
                         gchar **session_username)
{
  const gchar *cookie = request_raw_cookie_value(request, "philata_session");
  gchar *auth_session_token = NULL;
  gchar *csrf_token = NULL;
  GError *error = NULL;

  *session_username = NULL;

  if (config == NULL || cookie == NULL) {
    return FALSE;
  }

  if (!philata_session_split_cookie_value(cookie,
                                            &auth_session_token,
                                            &csrf_token,
                                            &error) ||
      !philata_session_validate(config, auth_session_token, session_username, &error)) {
    g_clear_error(&error);
    g_free(*session_username);
    g_free(auth_session_token);
    g_free(csrf_token);
    *session_username = NULL;
    return FALSE;
  }

  g_free(auth_session_token);
  g_free(csrf_token);

  return *session_username != NULL;
}

gboolean
request_authenticated_admin(const PhilataConfig *config,
                            const PhilataHttpRequest *request,
                            gchar **session_username,
                            gchar **session_token)
{
  const gchar *cookie = NULL;
  gchar *auth_session_token = NULL;
  gchar *csrf_token = NULL;
  GError *error = NULL;

  g_return_val_if_fail(session_username != NULL, FALSE);
  g_return_val_if_fail(session_token != NULL, FALSE);

  *session_username = NULL;
  *session_token = NULL;

  cookie = request_raw_cookie_value(request, "philata_session");
  if (cookie == NULL) {
    return FALSE;
  }

  if (!philata_session_split_cookie_value(cookie,
                                            &auth_session_token,
                                            &csrf_token,
                                            &error)) {
    g_clear_error(&error);
    g_free(auth_session_token);
    g_free(csrf_token);
    return FALSE;
  }

  if (!request_session_username(config, request, session_username)) {
    g_free(auth_session_token);
    g_free(csrf_token);
    return FALSE;
  }

  *session_token = g_strdup(cookie);
  g_free(auth_session_token);
  g_free(csrf_token);
  return TRUE;
}

gboolean
request_csrf_token_matches_session(const PhilataHttpRequest *request,
                                   const gchar *session_cookie)
{
  gchar *form_token = NULL;
  gchar *cookie_session_token = NULL;
  gchar *cookie_csrf_token = NULL;
  GError *error = NULL;
  gboolean matches = FALSE;

  if (session_cookie == NULL) {
    return FALSE;
  }

  if (!philata_session_split_cookie_value(session_cookie,
                                             &cookie_session_token,
                                             &cookie_csrf_token,
                                             &error)) {
    g_clear_error(&error);
    g_free(cookie_session_token);
    g_free(cookie_csrf_token);
    return FALSE;
  }

  form_token = request_form_value(request, "csrf_token");
  matches = form_token != NULL && g_strcmp0(form_token, cookie_csrf_token) == 0;
  g_free(form_token);
  g_free(cookie_session_token);
  g_free(cookie_csrf_token);
  return matches;
}

static gboolean
dispatch_request_inner(const PhilataConfig *config,
                       const PhilataHttpRequest *request,
                       PhilataHttpResponse *response);

/* 统一注入 HTTP 安全响应头（§6 防 XSS 等）。站点无 JS、无外置 CSS，故 script-src 'none'
 * 最大化 XSS 纵深防御；style-src 仅为 honeypot 的内联样式放开 'unsafe-inline'。 */
static void
apply_security_headers(PhilataHttpResponse *response)
{
  set_response_header(response, "Content-Security-Policy",
                      "default-src 'self'; img-src 'self'; script-src 'none'; "
                      "style-src 'self' 'unsafe-inline'; object-src 'none'; "
                      "base-uri 'self'; form-action 'self'; frame-ancestors 'none'");
  set_response_header(response, "X-Content-Type-Options", "nosniff");
  set_response_header(response, "X-Frame-Options", "DENY");
  set_response_header(response, "Referrer-Policy", "no-referrer");
}

gboolean
philata_http_dispatch_request(const PhilataConfig *config,
                                  const PhilataHttpRequest *request,
                                  PhilataHttpResponse *response)
{
  gboolean ok = dispatch_request_inner(config, request, response);

  if (ok && response != NULL) {
    apply_security_headers(response);
  }
  return ok;
}

static gboolean
dispatch_request_inner(const PhilataConfig *config,
                       const PhilataHttpRequest *request,
                       PhilataHttpResponse *response)
{
  gchar *username = NULL;
  gchar *password = NULL;
  gboolean authenticated = FALSE;
  gchar *session_token = NULL;
  gchar *session_username = NULL;
  gchar *csrf_token = NULL;
  GError *error = NULL;

  g_return_val_if_fail(request != NULL, FALSE);
  g_return_val_if_fail(request->method != NULL, FALSE);
  g_return_val_if_fail(request->path != NULL, FALSE);
  g_return_val_if_fail(response != NULL, FALSE);

  *response = (PhilataHttpResponse) { 0 };

  /* 依据请求语言协商并设置本线程 locale（§5.5）；各页面渲染据此选择 UI 语言。 */
  philata_render_apply_request_locale(request->accept_language);

  /* 标记本请求登录态：导航据此显示「管理登录」或「管理面板」。
   * 仅对会渲染页面/导航的路由查询会话；/health、/assets、/media 等资源路由跳过，
   * 避免每个静态/媒体请求都多打一次会话校验 DB 查询（§7 性能）。 */
  if (g_strcmp0(request->path, "/health") == 0 ||
      g_strcmp0(request->path, "/assets/theme.css") == 0 ||
      g_str_has_prefix(request->path, "/media/")) {
    philata_render_set_request_authenticated(FALSE);
  } else {
    gchar *auth_user = NULL;
    philata_render_set_request_authenticated(request_session_username(config, request, &auth_user));
    g_free(auth_user);
  }

  /* 健康检查端点（§8）：无认证，返回 JSON 状态，供负载均衡/监控探活。 */
  if (g_strcmp0(request->method, "GET") == 0 &&
      g_strcmp0(request->path, "/health") == 0) {
    static const gchar health_body[] = "{\"status\":\"ok\"}";
    guint8 *data = (guint8 *) g_memdup2(health_body, sizeof(health_body));
    set_binary_response(response, 200, "application/json", data, sizeof(health_body) - 1);
    return TRUE;
  }
  /* 主题样式表（§5.2 主题系统）：渲染 partials/theme.css.tpl，可被 override 目录覆盖。
   * 用 no-cache 让浏览器每次校验——主题/CSS 变更后即时可见，避免旧样式被长期缓存。 */
  if (g_strcmp0(request->method, "GET") == 0 &&
      g_strcmp0(request->path, "/assets/theme.css") == 0) {
    gchar *css = philata_render_theme_css();
    set_binary_response(response, 200, "text/css; charset=utf-8",
                        (guint8 *) css, css != NULL ? strlen(css) : 0);
    set_response_header(response, "Cache-Control", "no-cache");
    return TRUE;
  }
  if (g_strcmp0(request->method, "GET") == 0) {
    if (g_strcmp0(request->path, "/") == 0) {
      philata_handler_homepage(config, response);
      return TRUE;
    }
    if (g_strcmp0(request->path, "/collections") == 0) {
      philata_handler_collections(config, response);
      return TRUE;
    }
    if (g_strcmp0(request->path, "/search") == 0) {
      philata_handler_search(config, request, response);
      return TRUE;
    }
    if (g_strcmp0(request->path, "/tags") == 0) {
      philata_handler_tags(config, response);
      return TRUE;
    }
    if (g_str_has_prefix(request->path, "/tags/")) {
      philata_handler_tag_detail(config, request, response);
      return TRUE;
    }
    if (g_str_has_prefix(request->path, "/collections/")) {
      philata_handler_collection_detail(config, request, response);
      return TRUE;
    }
    if (g_str_has_prefix(request->path, "/stamps/")) {
      philata_handler_stamp_detail(config, request, response);
      return TRUE;
    }
    if (g_str_has_prefix(request->path, "/share/")) {
      philata_handler_share_view(config, request, response);
      return TRUE;
    }
    if (g_str_has_prefix(request->path, "/media/")) {
      philata_handler_media(config, request, response);
      return TRUE;
    }

    if (g_strcmp0(request->path, "/admin/login") == 0) {
      {
        gchar *logged_in = NULL;
        if (request_session_username(config, request, &logged_in)) {
          g_free(logged_in);
          set_redirect_response(response, 303, "/admin");
          return TRUE;
        }
      }
      philata_handler_admin_login_get(config, response);
      return TRUE;
    }

    if (g_strcmp0(request->path, "/admin") == 0) {
      if (!request_session_username(config, request, &session_username)) {
        set_redirect_response(response, 303, "/admin/login");
        return TRUE;
      }
      philata_handler_admin_dashboard(config, request, response, session_username);
      g_free(session_username);
      return TRUE;
    }

    if (g_strcmp0(request->path, "/admin/comments") == 0) {
      if (!request_session_username(config, request, &session_username)) {
        set_redirect_response(response, 303, "/admin/login");
        return TRUE;
      }
      philata_handler_admin_comments(config, request, response);
      g_free(session_username);
      return TRUE;
    }

    if (g_strcmp0(request->path, "/admin/collections/new") == 0) {
      if (!request_session_username(config, request, &session_username)) {
        set_redirect_response(response, 303, "/admin/login");
        return TRUE;
      }
      philata_handler_admin_collection_new(config, request, response);
      g_free(session_username);
      return TRUE;
    }

    if (g_str_has_prefix(request->path, "/admin/collections/") &&
        g_str_has_suffix(request->path, "/edit")) {
      gsize slug_len = strlen(request->path) - strlen("/admin/collections/") - strlen("/edit");
      gchar *slug = g_strndup(request->path + strlen("/admin/collections/"), slug_len);
      if (!request_session_username(config, request, &session_username)) {
        g_free(slug); set_redirect_response(response, 303, "/admin/login"); return TRUE;
      }
      philata_handler_admin_collection_edit(config, request, response, slug);
      g_free(session_username); g_free(slug); return TRUE;
    }

    if (g_str_has_prefix(request->path, "/admin/collections/") &&
        g_str_has_suffix(request->path, "/history")) {
      gsize slug_len = strlen(request->path) - strlen("/admin/collections/") - strlen("/history");
      gchar *slug = g_strndup(request->path + strlen("/admin/collections/"), slug_len);
      if (!request_session_username(config, request, &session_username)) {
        g_free(slug); set_redirect_response(response, 303, "/admin/login"); return TRUE;
      }
      philata_handler_admin_collection_history(config, request, response, slug);
      g_free(session_username); g_free(slug); return TRUE;
    }

    if (g_str_has_prefix(request->path, "/admin/collections/") &&
        g_str_has_suffix(request->path, "/shares/new")) {
      gsize slug_len = strlen(request->path) - strlen("/admin/collections/") - strlen("/shares/new");
      gchar *slug = g_strndup(request->path + strlen("/admin/collections/"), slug_len);
      if (!request_session_username(config, request, &session_username)) {
        g_free(slug); set_redirect_response(response, 303, "/admin/login"); return TRUE;
      }
      philata_handler_admin_share_new(config, request, response, slug);
      g_free(session_username); g_free(slug); return TRUE;
    }

    if (g_str_has_prefix(request->path, "/admin/collections/") &&
        g_str_has_suffix(request->path, "/shares")) {
      gsize slug_len = strlen(request->path) - strlen("/admin/collections/") - strlen("/shares");
      gchar *slug = g_strndup(request->path + strlen("/admin/collections/"), slug_len);
      if (!request_session_username(config, request, &session_username)) {
        g_free(slug); set_redirect_response(response, 303, "/admin/login"); return TRUE;
      }
      philata_handler_admin_share_list_get(config, request, response, slug);
      g_free(session_username); g_free(slug); return TRUE;
    }

    if (g_str_has_prefix(request->path, "/admin/collections/") &&
        g_str_has_suffix(request->path, "/stamps/new")) {
      gsize slug_len = strlen(request->path) - strlen("/admin/collections/") - strlen("/stamps/new");
      gchar *slug = g_strndup(request->path + strlen("/admin/collections/"), slug_len);
      if (!request_session_username(config, request, &session_username)) {
        g_free(slug); set_redirect_response(response, 303, "/admin/login"); return TRUE;
      }
      philata_handler_admin_stamp_new(config, request, response, slug);
      g_free(session_username); g_free(slug); return TRUE;
    }

    if (g_str_has_prefix(request->path, "/admin/stamps/") &&
        g_str_has_suffix(request->path, "/tags/new")) {
      gsize id_len = strlen(request->path) - strlen("/admin/stamps/") - strlen("/tags/new");
      gchar *id_text = g_strndup(request->path + strlen("/admin/stamps/"), id_len);
      if (!request_session_username(config, request, &session_username)) {
        g_free(id_text); set_redirect_response(response, 303, "/admin/login"); return TRUE;
      }
      philata_handler_admin_tag_new(config, request, response, id_text);
      g_free(session_username); g_free(id_text); return TRUE;
    }

    if (g_str_has_prefix(request->path, "/admin/stamps/") &&
        g_str_has_suffix(request->path, "/edit")) {
      guint64 sid = 0;
      gchar *id_text = g_strndup(request->path + strlen("/admin/stamps/"),
                                 strlen(request->path) - strlen("/admin/stamps/") - strlen("/edit"));
      if (!request_session_username(config, request, &session_username)) {
        g_free(id_text); set_redirect_response(response, 303, "/admin/login"); return TRUE;
      }
      if (philata_input_parse_uint64(id_text, &sid, NULL)) {
        philata_handler_admin_stamp_edit_get(config, request, response, (gint64) sid);
      } else {
        set_html_response(response, 404, philata_render_error_page(404, "未找到", "页面不存在"));
      }
      g_free(session_username); g_free(id_text); return TRUE;
    }

    if (g_str_has_prefix(request->path, "/admin/stamps/") &&
        g_str_has_suffix(request->path, "/exif")) {
      guint64 sid = 0;
      gchar *id_text = g_strndup(request->path + strlen("/admin/stamps/"),
                                 strlen(request->path) - strlen("/admin/stamps/") - strlen("/exif"));
      if (!request_session_username(config, request, &session_username)) {
        g_free(id_text); set_redirect_response(response, 303, "/admin/login"); return TRUE;
      }
      if (philata_input_parse_uint64(id_text, &sid, NULL)) {
        philata_handler_admin_stamp_exif_get(config, request, response, (gint64) sid);
      } else {
        set_html_response(response, 404, philata_render_error_page(404, "未找到", "页面不存在"));
      }
      g_free(session_username); g_free(id_text); return TRUE;
    }

    if (g_strcmp0(request->path, "/admin/backup") == 0) {
      if (!request_session_username(config, request, &session_username)) {
        set_redirect_response(response, 303, "/admin/login");
        return TRUE;
      }
      philata_handler_admin_backup_get(config, request, response);
      g_free(session_username);
      return TRUE;
    }

    if (g_strcmp0(request->path, "/admin/settings") == 0) {
      if (!request_session_username(config, request, &session_username)) {
        set_redirect_response(response, 303, "/admin/login");
        return TRUE;
      }
      philata_handler_admin_settings_get(config, request, response);
      g_free(session_username);
      return TRUE;
    }
  }

  if (g_strcmp0(request->method, "POST") == 0 && g_strcmp0(request->path, "/admin/login") == 0) {
    philata_handler_admin_login_post(config, request, response);
    return TRUE;
  }

  /* /admin/backup POST（§9.1）：受管理员认证 + CSRF + backup.enabled 开关保护。 */
  if (g_strcmp0(request->method, "POST") == 0 && g_strcmp0(request->path, "/admin/backup") == 0) {
    if (!request_authenticated_admin(config, request, &session_username, &csrf_token)) {
      set_redirect_response(response, 303, "/admin/login");
      g_free(session_username);
      g_free(csrf_token);
      return TRUE;
    }
    if (!request_csrf_token_matches_session(request, csrf_token)) {
      set_html_response(response, 403, philata_render_error_page(403, "请求无效", "CSRF 校验失败"));
      g_free(session_username);
      g_free(csrf_token);
      return TRUE;
    }
    philata_handler_admin_backup_post(config, request, response, csrf_token);
    g_free(session_username);
    g_free(csrf_token);
    return TRUE;
  }

  /* /admin/settings POST（§3 可配置化）：管理员认证 + CSRF 保护；保存网站标题与图标。 */
  if (g_strcmp0(request->method, "POST") == 0 && g_strcmp0(request->path, "/admin/settings") == 0) {
    if (!request_authenticated_admin(config, request, &session_username, &csrf_token)) {
      set_redirect_response(response, 303, "/admin/login");
      g_free(session_username);
      g_free(csrf_token);
      return TRUE;
    }
    if (!request_csrf_token_matches_session(request, csrf_token)) {
      set_html_response(response, 403, philata_render_error_page(403, "请求无效", "CSRF 校验失败"));
      g_free(session_username);
      g_free(csrf_token);
      return TRUE;
    }
    philata_handler_admin_settings_post(config, request, response, csrf_token);
    g_free(session_username);
    g_free(csrf_token);
    return TRUE;
  }
  if (g_strcmp0(request->method, "POST") == 0 && g_str_has_prefix(request->path, "/share/")) {
    philata_handler_share_post(config, request, response);
    return TRUE;
  }

  if (g_strcmp0(request->method, "POST") == 0 &&
      g_str_has_prefix(request->path, "/stamps/") &&
      g_str_has_suffix(request->path, "/comments")) {
    const gchar *id_start = request->path + strlen("/stamps/");
    gsize id_length = strlen(request->path) - strlen("/stamps/") - strlen("/comments");
    gchar *id_text = g_strndup(id_start, id_length);
    philata_handler_stamp_comment_post(config, request, response, id_text);
    g_free(id_text);
    return TRUE;
  }

  if (g_strcmp0(request->method, "POST") == 0 &&
      g_str_has_prefix(request->path, "/admin/comments/") &&
      g_str_has_suffix(request->path, "/moderate")) {
    const gchar *id_start = request->path + strlen("/admin/comments/");
    gsize id_length = strlen(request->path) - strlen("/admin/comments/") - strlen("/moderate");
    gchar *id_text = g_strndup(id_start, id_length);

    if (!request_authenticated_admin(config, request, &session_username, &csrf_token)) {
      g_free(id_text);
      set_redirect_response(response, 303, "/admin/login");
      return TRUE;
    }
    if (!request_csrf_token_matches_session(request, csrf_token)) {
      set_html_response(response, 403, philata_render_error_page(403, "禁止访问", "CSRF 验证失败"));
      g_free(session_username);
      g_free(csrf_token);
      g_free(id_text);
      return TRUE;
    }

    philata_handler_admin_comment_moderate_post(config, request, response, id_text);
    g_free(session_username);
    g_free(csrf_token);
    g_free(id_text);
    return TRUE;
  }

  if (g_strcmp0(request->method, "POST") == 0 &&
      g_str_has_prefix(request->path, "/admin/collection-revisions/") &&
      g_str_has_suffix(request->path, "/restore")) {
    const gchar *id_start = request->path + strlen("/admin/collection-revisions/");
    gsize id_length = strlen(request->path) - strlen("/admin/collection-revisions/") - strlen("/restore");
    gchar *id_text = g_strndup(id_start, id_length);
    guint64 revision_id = 0;
    gboolean restored = FALSE;

    if (!request_authenticated_admin(config, request, &session_username, &csrf_token)) {
      g_free(id_text);
      set_redirect_response(response, 303, "/admin/login");
      return TRUE;
    }

    if (!request_csrf_token_matches_session(request, csrf_token)) {
      set_html_response(response, 403, philata_render_error_page(403, "禁止访问", "CSRF 验证失败"));
      g_free(session_username);
      g_free(csrf_token);
      g_free(id_text);
      return TRUE;
    }

    if (!philata_input_parse_uint64(id_text, &revision_id, &error) ||
        !philata_collection_restore_revision(config, (gint64) revision_id, &restored, &error)) {
      g_clear_error(&error);
      set_html_response(response, 400, philata_render_error_page(400, "请求无效", "请求参数无效"));
    } else {
      set_redirect_response(response, 303, "/admin");
    }

    g_free(session_username);
    g_free(csrf_token);
    g_free(id_text);
    return TRUE;
  }

  if (g_strcmp0(request->method, "POST") == 0 &&
      g_str_has_prefix(request->path, "/admin/collections/") &&
      g_str_has_suffix(request->path, "/revoke")) {
    const gchar *rest = request->path + strlen("/admin/collections/");
    const gchar *marker = strstr(rest, "/shares/");
    if (marker == NULL) {
      set_html_response(response, 404, philata_render_error_page(404, "未找到", "页面不存在"));
      return TRUE;
    }
    gchar *slug = g_strndup(rest, (gsize)(marker - rest));
    const gchar *token_start = marker + strlen("/shares/");
    gsize token_len = strlen(token_start) - strlen("/revoke");
    gchar *token = g_strndup(token_start, token_len);
    if (!request_authenticated_admin(config, request, &session_username, &csrf_token)) {
      g_free(slug); g_free(token);
      set_redirect_response(response, 303, "/admin/login");
      return TRUE;
    }
    if (!request_csrf_token_matches_session(request, csrf_token)) {
      set_html_response(response, 403, philata_render_error_page(403, "禁止访问", "CSRF 验证失败"));
      g_free(session_username); g_free(csrf_token); g_free(slug); g_free(token);
      return TRUE;
    }
    philata_handler_admin_share_revoke_post(config, request, response, slug, token, csrf_token);
    g_free(session_username); g_free(csrf_token); g_free(slug); g_free(token);
    return TRUE;
  }

  if (g_strcmp0(request->method, "POST") == 0 &&
      g_str_has_prefix(request->path, "/admin/collections/") &&
      g_str_has_suffix(request->path, "/shares")) {
    const gchar *slug_start = request->path + strlen("/admin/collections/");
    gsize slug_length = strlen(request->path) - strlen("/admin/collections/") - strlen("/shares");
    gchar *slug = g_strndup(slug_start, slug_length);
    PhilataCollection *collection = NULL;
    gchar *share_password = NULL;
    gchar *share_token = NULL;
    gchar *share_path = NULL;
    gchar *expires_at = NULL;

    if (!request_authenticated_admin(config, request, &session_username, &csrf_token)) {
      g_free(slug);
      set_redirect_response(response, 303, "/admin/login");
      return TRUE;
    }

    if (!request_csrf_token_matches_session(request, csrf_token)) {
      set_html_response(response, 403, philata_render_error_page(403, "禁止访问", "CSRF 验证失败"));
      g_free(session_username);
      g_free(csrf_token);
      g_free(slug);
      return TRUE;
    }

    share_password = request_form_value(request, "password");
    {
      gchar *days_text = request_form_value(request, "valid_days");
      if (days_text != NULL && days_text[0] != '\0') {
        guint64 days = 0;
        if (philata_input_parse_uint64(days_text, &days, NULL) && days > 0) {
          GDateTime *now = g_date_time_new_now_utc();
          GDateTime *exp = g_date_time_add_days(now, (gint) days);
          expires_at = g_date_time_format(exp, "%Y-%m-%d %H:%M:%S");
          g_date_time_unref(now);
          g_date_time_unref(exp);
        }
      }
      g_free(days_text);
    }
    if (config != NULL &&
        philata_collection_get_by_slug(config, slug, &collection, &error) &&
        collection != NULL &&
        share_password != NULL &&
        philata_share_create_collection_link(config,
                                                collection->id,
                                                share_password,
                                                expires_at,
                                                &share_token,
                                                &error) &&
        share_token != NULL) {
      share_path = g_strdup_printf("/share/%s", share_token);
      set_html_response(response, 200, philata_render_admin_share_created(collection, share_path));
    } else {
      const gchar *message = error != NULL ? error->message : "invalid share request";
      if (collection != NULL) {
        set_html_response(response, 400, philata_render_admin_share_form(collection, message, csrf_token));
      } else {
        set_html_response(response, 404, philata_render_error_page(404, "未找到", "页面不存在"));
      }
      g_clear_error(&error);
    }

    philata_collection_free(collection);
    g_free(session_username);
    g_free(csrf_token);
    g_free(slug);
    g_free(share_password);
    g_free(share_token);
    g_free(expires_at);
    g_free(share_path);
    return TRUE;
  }

  if (g_strcmp0(request->method, "POST") == 0 &&
      g_str_has_prefix(request->path, "/admin/collections/") &&
      g_str_has_suffix(request->path, "/update")) {
    const gchar *slug_start = request->path + strlen("/admin/collections/");
    gsize slug_length = strlen(request->path) - strlen("/admin/collections/") - strlen("/update");
    gchar *current_slug = g_strndup(slug_start, slug_length);
    gchar *new_slug = NULL;
    gchar *title = NULL;
    gchar *description = NULL;
    gboolean updated = FALSE;
    PhilataCollection *collection = NULL;

    if (!request_authenticated_admin(config, request, &session_username, &csrf_token)) {
      g_free(current_slug);
      set_redirect_response(response, 303, "/admin/login");
      return TRUE;
    }

    if (!request_csrf_token_matches_session(request, csrf_token)) {
      set_html_response(response, 403, philata_render_error_page(403, "禁止访问", "CSRF 验证失败"));
      g_free(session_username);
      g_free(csrf_token);
      g_free(current_slug);
      return TRUE;
    }

    new_slug = request_form_value(request, "slug");
    title = request_form_value(request, "title");
    description = request_form_value(request, "description");

    if (config != NULL &&
        philata_collection_get_by_slug(config, current_slug, &collection, &error) &&
        collection != NULL &&
        new_slug != NULL &&
        title != NULL &&
        philata_collection_update(config,
                                      current_slug,
                                      new_slug,
                                      title,
                                      description != NULL ? description : "",
                                      request_checkbox_enabled(request, "is_public"),
                                      &updated,
                                      &error) &&
        updated) {
      set_redirect_response(response, 303, "/admin");
    } else {
      const gchar *message = error != NULL ? error->message : "invalid collection";
      if (collection == NULL && config != NULL) {
        g_clear_error(&error);
        set_html_response(response, 404, philata_render_error_page(404, "未找到", "页面不存在"));
      } else {
        if (collection != NULL) {
          g_free(collection->slug);
          collection->slug = g_strdup(new_slug != NULL ? new_slug : "");
          g_free(collection->title);
          collection->title = g_strdup(title != NULL ? title : "");
          g_free(collection->description);
          collection->description = g_strdup(description != NULL ? description : "");
          collection->is_public = request_checkbox_enabled(request, "is_public");
        }
        set_html_response(response,
                          error != NULL &&
                          g_error_matches(error, PHILATA_COLLECTION_ERROR, PHILATA_COLLECTION_ERROR_ALREADY_EXISTS)
                            ? 409
                            : 400,
                          philata_render_admin_collection_edit_form(collection,
                                                                        NULL,
                                                                        message,
                                                                        csrf_token));
        g_clear_error(&error);
      }
    }

    philata_collection_free(collection);
    g_free(session_username);
    g_free(csrf_token);
    g_free(current_slug);
    g_free(new_slug);
    g_free(title);
    g_free(description);
    return TRUE;
  }

  if (g_strcmp0(request->method, "POST") == 0 &&
      g_str_has_prefix(request->path, "/admin/collections/") &&
      g_str_has_suffix(request->path, "/delete")) {
    const gchar *slug_start = request->path + strlen("/admin/collections/");
    gsize slug_length = strlen(request->path) - strlen("/admin/collections/") - strlen("/delete");
    gchar *slug = g_strndup(slug_start, slug_length);
    PhilataCollection *collection = NULL;
    GPtrArray *stamps = NULL;
    gboolean deleted = FALSE;

    if (!request_authenticated_admin(config, request, &session_username, &csrf_token)) {
      g_free(slug);
      set_redirect_response(response, 303, "/admin/login");
      return TRUE;
    }

    if (!request_csrf_token_matches_session(request, csrf_token)) {
      set_html_response(response, 403, philata_render_error_page(403, "禁止访问", "CSRF 验证失败"));
      g_free(session_username);
      g_free(csrf_token);
      g_free(slug);
      return TRUE;
    }

    if (config != NULL &&
        philata_collection_get_by_slug(config, slug, &collection, &error) &&
        collection != NULL) {
      stamps = philata_stamp_list_for_collection(config, collection->id, &error);
      g_clear_error(&error);
    } else {
      g_clear_error(&error);
    }

    if (!philata_collection_delete(config, slug, &deleted, &error)) {
      g_clear_error(&error);
      set_html_response(response, 500, philata_render_error_page(500, "服务器错误", "服务器内部错误"));
    } else {
      if (deleted && stamps != NULL) {
        for (guint i = 0; i < stamps->len; i++) {
          PhilataStamp *stamp = g_ptr_array_index(stamps, i);
          if (stamp != NULL && stamp->image_path != NULL && stamp->image_path[0] != '\0') {
            gchar *absolute_path = philata_storage_absolute_path(config, stamp->image_path);
            if (absolute_path != NULL) {
              g_remove(absolute_path);
              g_free(absolute_path);
            }
          }
        }
      }
      set_redirect_response(response, 303, "/admin");
    }

    if (stamps != NULL) {
      g_ptr_array_unref(stamps);
    }
    philata_collection_free(collection);
    g_free(session_username);
    g_free(csrf_token);
    g_free(slug);
    return TRUE;
  }

  if (g_strcmp0(request->method, "POST") == 0 && g_strcmp0(request->path, "/admin/logout") == 0) {
    if (!request_authenticated_admin(config, request, &session_username, &csrf_token)) {
      set_redirect_response(response, 303, "/admin/login");
      g_free(session_username);
      g_free(csrf_token);
      return TRUE;
    }

    if (!request_csrf_token_matches_session(request, csrf_token)) {
      set_html_response(response, 403, philata_render_error_page(403, "禁止访问", "CSRF 验证失败"));
      g_free(session_username);
      g_free(csrf_token);
      return TRUE;
    }

    if (!philata_session_revoke(config, csrf_token, &error)) {
      g_clear_error(&error);
      set_html_response(response, 500, philata_render_error_page(500, "服务器错误", "服务器内部错误"));
      g_free(session_username);
      g_free(csrf_token);
      return TRUE;
    }

    set_redirect_response(response, 303, "/admin/login");
    set_response_header(response,
                        "Set-Cookie",
                        build_session_cookie_value(config, NULL, TRUE));
    g_free(session_username);
    g_free(csrf_token);
    return TRUE;
  }

  if (g_strcmp0(request->method, "POST") == 0 && g_strcmp0(request->path, "/admin/collections") == 0) {
    gchar *slug = NULL;
    gchar *title = NULL;
    gchar *description = NULL;

    if (!request_authenticated_admin(config, request, &session_username, &csrf_token)) {
      set_redirect_response(response, 303, "/admin/login");
      return TRUE;
    }

    if (!request_csrf_token_matches_session(request, csrf_token)) {
      set_html_response(response, 403, philata_render_error_page(403, "禁止访问", "CSRF 验证失败"));
      g_free(session_username);
      g_free(csrf_token);
      return TRUE;
    }

    slug = request_form_value(request, "slug");
    title = request_form_value(request, "title");
    description = request_form_value(request, "description");

    if (slug == NULL || title == NULL ||
        !philata_collection_create(config,
                                       slug,
                                       title,
                                       description != NULL ? description : "",
                                       request_checkbox_enabled(request, "is_public"),
                                       NULL,
                                       &error)) {
      const gchar *message = error != NULL ? error->message : "invalid collection";
      set_html_response(response,
                        error != NULL &&
                        g_error_matches(error, PHILATA_COLLECTION_ERROR, PHILATA_COLLECTION_ERROR_ALREADY_EXISTS)
                          ? 409
                          : 400,
                        philata_render_admin_collection_form(message,
                                                                 slug,
                                                                 title,
                                                                 description,
                                                                 request_checkbox_enabled(request, "is_public"),
                                                                 csrf_token));
      g_clear_error(&error);
      g_free(session_username);
      g_free(csrf_token);
      g_free(slug);
      g_free(title);
      g_free(description);
      return TRUE;
    }

    set_redirect_response(response, 303, "/admin");
    g_free(session_username);
    g_free(csrf_token);
    g_free(slug);
    g_free(title);
    g_free(description);
    return TRUE;
  }

  if (g_strcmp0(request->method, "POST") == 0 && g_strcmp0(request->path, "/admin/stamps") == 0) {
    gchar *collection_slug = NULL;
    gchar *title = NULL;
    gchar *description = NULL;
    PhilataCollection *collection = NULL;
    GPtrArray *uploads = NULL;
    guint created = 0;
    guint i;

    if (!request_authenticated_admin(config, request, &session_username, &csrf_token)) {
      set_redirect_response(response, 303, "/admin/login");
      return TRUE;
    }

    if (!request_csrf_token_matches_session(request, csrf_token)) {
      set_html_response(response, 403, philata_render_error_page(403, "禁止访问", "CSRF 验证失败"));
      g_free(session_username);
      g_free(csrf_token);
      return TRUE;
    }

    collection_slug = request_form_value(request, "collection_slug");
    title = request_form_value(request, "title");
    description = request_form_value(request, "description");
    uploads = request_file_values(request, "image");

    if (collection_slug == NULL || title == NULL ||
        !philata_collection_get_by_slug(config, collection_slug, &collection, &error) ||
        collection == NULL ||
        uploads == NULL || uploads->len == 0) {
      const gchar *message = error != NULL ? error->message
                                           : "请选择收藏、填写标题并至少上传一张图片";
      set_html_response(response, 400,
                        philata_render_admin_stamp_form(collection, message, title,
                                                            description, NULL, csrf_token));
      g_clear_error(&error);
      philata_collection_free(collection);
      g_free(session_username);
      g_free(csrf_token);
      g_free(collection_slug);
      g_free(title);
      g_free(description);
      return TRUE;
    }

    /* 逐文件导入（批量/多文件上传，§4）：单文件用表单标题，多文件以文件名为标题。
     * best-effort：跳过无法存储/创建的文件，每张图自动提取 EXIF（§4.5）。 */
    for (i = 0; i < uploads->len; i++) {
      PhilataHttpUpload *upload = g_ptr_array_index(uploads, i);
      gchar *stored_image_path = NULL;
      gchar *stamp_title = NULL;
      gint64 new_stamp_id = 0;

      if (upload == NULL || upload->data == NULL || upload->data->len == 0) {
        continue;
      }

      stamp_title = (uploads->len == 1) ? g_strdup(title) : filename_to_title(upload->filename);
      if (stamp_title == NULL || stamp_title[0] == '\0') {
        g_free(stamp_title);
        stamp_title = g_strdup(title);
      }

      if (!philata_storage_store_image(config, upload->filename, upload->data->data,
                                           upload->data->len, &stored_image_path, &error)) {
        g_clear_error(&error);
        g_free(stored_image_path);
        g_free(stamp_title);
        continue;
      }
      if (!philata_stamp_create(config, collection->id, stamp_title,
                                    description != NULL ? description : "",
                                    stored_image_path, &new_stamp_id, &error)) {
        gchar *absolute_path = philata_storage_absolute_path(config, stored_image_path);
        if (absolute_path != NULL) {
          g_remove(absolute_path);
          g_free(absolute_path);
        }
        g_clear_error(&error);
        g_free(stored_image_path);
        g_free(stamp_title);
        continue;
      }

      if (new_stamp_id > 0) {
        PhilataExif *exif = NULL;
        if (philata_exif_extract(upload->data->data, upload->data->len, &exif, NULL)) {
          philata_stamp_set_exif(config, new_stamp_id, exif, NULL);
          philata_exif_free(exif);
        }
      }

      created += 1;
      g_free(stored_image_path);
      g_free(stamp_title);
    }

    if (created == 0) {
      set_html_response(response, 400,
                        philata_render_admin_stamp_form(collection, "没有可导入的有效图片",
                                                            title, description, NULL, csrf_token));
      philata_collection_free(collection);
      g_free(session_username);
      g_free(csrf_token);
      g_free(collection_slug);
      g_free(title);
      g_free(description);
      return TRUE;
    }

    set_redirect_response(response, 303, g_strdup_printf("/collections/%s", collection->slug));
    philata_collection_free(collection);
    g_free(session_username);
    g_free(csrf_token);
    g_free(collection_slug);
    g_free(title);
    g_free(description);
    return TRUE;
  }

  if (g_strcmp0(request->method, "POST") == 0 &&
      g_str_has_prefix(request->path, "/admin/stamps/") &&
      g_str_has_suffix(request->path, "/tags")) {
    guint64 stamp_id = 0;
    gchar *id_text = g_strndup(request->path + strlen("/admin/stamps/"),
                               strlen(request->path) - strlen("/admin/stamps/") - strlen("/tags"));
    gchar *category = NULL;
    gchar *value = NULL;
    PhilataStamp *stamp = NULL;

    if (!request_authenticated_admin(config, request, &session_username, &csrf_token)) {
      g_free(id_text);
      set_redirect_response(response, 303, "/admin/login");
      return TRUE;
    }

    if (!request_csrf_token_matches_session(request, csrf_token)) {
      set_html_response(response, 403, philata_render_error_page(403, "禁止访问", "CSRF 验证失败"));
      g_free(session_username);
      g_free(csrf_token);
      g_free(id_text);
      return TRUE;
    }

    category = request_form_value(request, "category");
    value = request_form_value(request, "value");

    if (!philata_input_parse_uint64(id_text, &stamp_id, &error) ||
        config == NULL ||
        !philata_stamp_get_by_id(config, (gint64) stamp_id, &stamp, &error) ||
        stamp == NULL ||
        category == NULL ||
        value == NULL ||
        !philata_tag_attach_to_stamp(config, (gint64) stamp_id, category, value, NULL, &error)) {
      const gchar *message = error != NULL ? error->message : "invalid tag";
      set_html_response(response,
                        400,
                        philata_render_admin_tag_form(stamp, message, category, value, csrf_token));
      g_clear_error(&error);
      philata_stamp_free(stamp);
      g_free(session_username);
      g_free(csrf_token);
      g_free(id_text);
      g_free(category);
      g_free(value);
      return TRUE;
    }

    set_redirect_response(response, 303, g_strdup_printf("/stamps/%" G_GINT64_FORMAT, (gint64) stamp_id));
    philata_stamp_free(stamp);
    g_free(session_username);
    g_free(csrf_token);
    g_free(id_text);
    g_free(category);
    g_free(value);
    return TRUE;
  }
  if (g_strcmp0(request->method, "POST") == 0 &&
      g_str_has_prefix(request->path, "/admin/stamps/") &&
      g_str_has_suffix(request->path, "/update")) {
    guint64 sid = 0;
    gchar *id_text = g_strndup(request->path + strlen("/admin/stamps/"),
                               strlen(request->path) - strlen("/admin/stamps/") - strlen("/update"));
    if (!request_authenticated_admin(config, request, &session_username, &csrf_token)) {
      g_free(id_text); set_redirect_response(response, 303, "/admin/login"); return TRUE;
    }
    if (!request_csrf_token_matches_session(request, csrf_token)) {
      set_html_response(response, 403, philata_render_error_page(403, "禁止访问", "CSRF 验证失败"));
      g_free(session_username); g_free(csrf_token); g_free(id_text); return TRUE;
    }
    if (philata_input_parse_uint64(id_text, &sid, NULL)) {
      philata_handler_admin_stamp_update_post(config, request, response, (gint64) sid, csrf_token);
    } else {
      set_html_response(response, 404, philata_render_error_page(404, "未找到", "页面不存在"));
    }
    g_free(session_username); g_free(csrf_token); g_free(id_text); return TRUE;
  }

  if (g_strcmp0(request->method, "POST") == 0 &&
      g_str_has_prefix(request->path, "/admin/stamps/") &&
      g_str_has_suffix(request->path, "/delete")) {
    guint64 sid = 0;
    gchar *id_text = g_strndup(request->path + strlen("/admin/stamps/"),
                               strlen(request->path) - strlen("/admin/stamps/") - strlen("/delete"));
    if (!request_authenticated_admin(config, request, &session_username, &csrf_token)) {
      g_free(id_text); set_redirect_response(response, 303, "/admin/login"); return TRUE;
    }
    if (!request_csrf_token_matches_session(request, csrf_token)) {
      set_html_response(response, 403, philata_render_error_page(403, "禁止访问", "CSRF 验证失败"));
      g_free(session_username); g_free(csrf_token); g_free(id_text); return TRUE;
    }
    if (philata_input_parse_uint64(id_text, &sid, NULL)) {
      philata_handler_admin_stamp_delete_post(config, request, response, (gint64) sid, csrf_token);
    } else {
      set_html_response(response, 404, philata_render_error_page(404, "未找到", "页面不存在"));
    }
    g_free(session_username); g_free(csrf_token); g_free(id_text); return TRUE;
  }

  if (g_strcmp0(request->method, "POST") == 0 &&
      g_str_has_prefix(request->path, "/admin/stamps/") &&
      g_str_has_suffix(request->path, "/tags/remove")) {
    guint64 sid = 0;
    gchar *id_text = g_strndup(request->path + strlen("/admin/stamps/"),
                               strlen(request->path) - strlen("/admin/stamps/") - strlen("/tags/remove"));
    if (!request_authenticated_admin(config, request, &session_username, &csrf_token)) {
      g_free(id_text); set_redirect_response(response, 303, "/admin/login"); return TRUE;
    }
    if (!request_csrf_token_matches_session(request, csrf_token)) {
      set_html_response(response, 403, philata_render_error_page(403, "禁止访问", "CSRF 验证失败"));
      g_free(session_username); g_free(csrf_token); g_free(id_text); return TRUE;
    }
    if (philata_input_parse_uint64(id_text, &sid, NULL)) {
      philata_handler_admin_tag_remove_post(config, request, response, (gint64) sid, csrf_token);
    } else {
      set_html_response(response, 404, philata_render_error_page(404, "未找到", "页面不存在"));
    }
    g_free(session_username); g_free(csrf_token); g_free(id_text); return TRUE;
  }

  if (g_strcmp0(request->method, "POST") == 0 &&
      g_str_has_prefix(request->path, "/admin/stamps/") &&
      g_str_has_suffix(request->path, "/exif")) {
    guint64 stamp_id = 0;
    gchar *id_text = g_strndup(request->path + strlen("/admin/stamps/"),
                               strlen(request->path) - strlen("/admin/stamps/") - strlen("/exif"));
    PhilataStamp *stamp = NULL;
    PhilataExif exif;

    if (!request_authenticated_admin(config, request, &session_username, &csrf_token)) {
      g_free(id_text);
      set_redirect_response(response, 303, "/admin/login");
      return TRUE;
    }

    if (!request_csrf_token_matches_session(request, csrf_token)) {
      set_html_response(response, 403, philata_render_error_page(403, "禁止访问", "CSRF 验证失败"));
      g_free(session_username);
      g_free(csrf_token);
      g_free(id_text);
      return TRUE;
    }

    /* 管理员手动覆盖/编辑 EXIF（§4.5）。表单未填的字段写空串。 */
    memset(&exif, 0, sizeof(exif));
    exif.taken_at = request_form_value(request, "exif_taken_at");
    exif.camera_make = request_form_value(request, "exif_camera_make");
    exif.camera_model = request_form_value(request, "exif_camera_model");
    exif.gps_latitude = request_form_value(request, "exif_gps_latitude");
    exif.gps_longitude = request_form_value(request, "exif_gps_longitude");

    if (!philata_input_parse_uint64(id_text, &stamp_id, &error) ||
        config == NULL ||
        !philata_stamp_get_by_id(config, (gint64) stamp_id, &stamp, &error) ||
        stamp == NULL ||
        !philata_stamp_set_exif(config, (gint64) stamp_id, &exif, &error)) {
      const gchar *message = error != NULL ? error->message : "invalid stamp";
      set_html_response(response, 400, philata_render_error_page(400, "保存失败", message));
      g_clear_error(&error);
      philata_stamp_free(stamp);
      g_free(session_username);
      g_free(csrf_token);
      g_free(id_text);
      g_free(exif.taken_at);
      g_free(exif.camera_make);
      g_free(exif.camera_model);
      g_free(exif.gps_latitude);
      g_free(exif.gps_longitude);
      return TRUE;
    }

    set_redirect_response(response, 303, g_strdup_printf("/stamps/%" G_GINT64_FORMAT, (gint64) stamp_id));
    philata_stamp_free(stamp);
    g_free(session_username);
    g_free(csrf_token);
    g_free(id_text);
    g_free(exif.taken_at);
    g_free(exif.camera_make);
    g_free(exif.camera_model);
    g_free(exif.gps_latitude);
    g_free(exif.gps_longitude);
    return TRUE;
  }

  set_html_response(response, 404, philata_render_error_page(404, "未找到", "页面不存在"));
  return TRUE;
}

void
philata_http_response_clear(PhilataHttpResponse *response)
{
  if (response == NULL) {
    return;
  }

  g_clear_pointer(&response->content_type, g_free);
  g_clear_pointer(&response->body, g_free);
  g_clear_pointer(&response->headers, g_hash_table_unref);
  response->status_code = 0;
  response->body_length = 0;
}

PhilataHttpServer *
philata_http_server_start(const PhilataConfig *config,
                              GError **error)
{
  PhilataHttpServer *server = NULL;
  struct sockaddr_storage sockaddr = { 0 };
  socklen_t sockaddr_len = 0;

  g_return_val_if_fail(config != NULL, NULL);

  if (!resolve_http_bind_address(config->http_listen, config->http_port,
                                (struct sockaddr *) &sockaddr,
                                &sockaddr_len,
                                error)) {
    return NULL;
  }

  server = g_new0(PhilataHttpServer, 1);
  server->config = config;
  server->daemon = MHD_start_daemon(MHD_USE_INTERNAL_POLLING_THREAD,
                                    config->http_port,
                                    NULL,
                                    NULL,
                                    &handle_http_request,
                                    server,
                                    MHD_OPTION_SOCK_ADDR,
                                    (struct sockaddr *) &sockaddr,
#ifdef MHD_OPTION_SOCK_ADDR_LEN
                                    MHD_OPTION_SOCK_ADDR_LEN,
                                    sockaddr_len,
#endif
                                    MHD_OPTION_END);
  if (server->daemon == NULL) {
    g_set_error(error,
                g_quark_from_static_string("philata-http-server-error"),
                1,
                "failed to start HTTP server on port %u",
                config->http_port);
    g_free(server);
    return NULL;
  }

  return server;
}

void
philata_http_server_stop(PhilataHttpServer *server)
{
  if (server == NULL) {
    return;
  }

  if (server->daemon != NULL) {
    MHD_stop_daemon(server->daemon);
  }

  g_free(server);
}
