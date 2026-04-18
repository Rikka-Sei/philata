#include "philatelist/http_server.h"

#include <microhttpd.h>

#include "philatelist/auth.h"
#include "philatelist/render.h"
#include "philatelist/session.h"

typedef struct {
  GHashTable *form_fields;
  struct MHD_PostProcessor *post_processor;
} HttpConnectionState;

struct _PhilatelistHttpServer {
  const PhilatelistConfig *config;
  struct MHD_Daemon *daemon;
};

static void
connection_state_free(HttpConnectionState *state)
{
  if (state == NULL) {
    return;
  }

  if (state->form_fields != NULL) {
    g_hash_table_unref(state->form_fields);
  }

  if (state->post_processor != NULL) {
    MHD_destroy_post_processor(state->post_processor);
  }

  g_free(state);
}

static void
set_html_response(PhilatelistHttpResponse *response,
                  guint status_code,
                  gchar *body)
{
  response->status_code = status_code;
  response->content_type = g_strdup("text/html; charset=utf-8");
  response->body = body;
}

static void
set_redirect_response(PhilatelistHttpResponse *response,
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

static void
set_response_header(PhilatelistHttpResponse *response,
                    const gchar *name,
                    const gchar *value)
{
  if (response->headers == NULL) {
    response->headers = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, g_free);
  }

  g_hash_table_replace(response->headers, g_strdup(name), g_strdup(value));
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

  (void) kind;
  (void) filename;
  (void) content_type;
  (void) transfer_encoding;
  (void) off;

  if (key == NULL || size == 0) {
    return MHD_YES;
  }

  existing = g_hash_table_lookup(state->form_fields, key);
  chunk = g_strndup(data, size);
  combined = existing != NULL ? g_strconcat(existing, chunk, NULL) : g_strdup(chunk);
  g_hash_table_replace(state->form_fields, g_strdup(key), combined);
  g_free(chunk);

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
  PhilatelistHttpServer *server = cls;
  HttpConnectionState *state = *connection_cls;
  PhilatelistHttpRequest request = { 0 };
  PhilatelistHttpResponse response = { 0 };
  struct MHD_Response *mhd_response = NULL;
  enum MHD_Result result = MHD_NO;
  const gchar *cookie_value = NULL;
  GHashTableIter iter;
  gpointer header_name = NULL;
  gpointer header_value = NULL;

  (void) version;

  if (state == NULL) {
    state = g_new0(HttpConnectionState, 1);
    state->form_fields = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, g_free);
    if (g_strcmp0(method, "POST") == 0) {
      state->post_processor = MHD_create_post_processor(connection,
                                                        64 * 1024,
                                                        &collect_post_field,
                                                        state);
    }
    *connection_cls = state;
    return MHD_YES;
  }

  if (g_strcmp0(method, "POST") == 0 && *upload_data_size != 0) {
    if (state->post_processor != NULL) {
      MHD_post_process(state->post_processor, upload_data, *upload_data_size);
    }
    *upload_data_size = 0;
    return MHD_YES;
  }

  request.method = method;
  request.path = url;
  request.form_fields = state->form_fields;
  request.cookies = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, g_free);

  cookie_value = MHD_lookup_connection_value(connection, MHD_COOKIE_KIND, "philatelist_session");
  if (cookie_value != NULL) {
    g_hash_table_replace(request.cookies,
                         g_strdup("philatelist_session"),
                         g_strdup(cookie_value));
  }

  if (!philatelist_http_dispatch_request(server->config, &request, &response)) {
    g_hash_table_unref(request.cookies);
    connection_state_free(state);
    *connection_cls = NULL;
    return MHD_NO;
  }

  mhd_response = MHD_create_response_from_buffer(response.body != NULL ? strlen(response.body) : 0,
                                                 response.body,
                                                 MHD_RESPMEM_MUST_FREE);
  if (mhd_response == NULL) {
    g_hash_table_unref(request.cookies);
    philatelist_http_response_clear(&response);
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
  philatelist_http_response_clear(&response);
  connection_state_free(state);
  *connection_cls = NULL;
  return result;
}

static gchar *
request_form_value(const PhilatelistHttpRequest *request,
                   const gchar *key)
{
  const gchar *value = NULL;

  if (request->form_fields == NULL) {
    return NULL;
  }

  value = g_hash_table_lookup(request->form_fields, key);
  return value != NULL ? g_strdup(value) : NULL;
}

static const gchar *
request_cookie_value(const PhilatelistHttpRequest *request,
                     const gchar *key)
{
  if (request->cookies == NULL) {
    return NULL;
  }

  return g_hash_table_lookup(request->cookies, key);
}

gboolean
philatelist_http_dispatch_request(const PhilatelistConfig *config,
                                  const PhilatelistHttpRequest *request,
                                  PhilatelistHttpResponse *response)
{
  gchar *username = NULL;
  gchar *password = NULL;
  gboolean authenticated = FALSE;
  gchar *session_token = NULL;
  gchar *session_username = NULL;
  GError *error = NULL;

  g_return_val_if_fail(request != NULL, FALSE);
  g_return_val_if_fail(request->method != NULL, FALSE);
  g_return_val_if_fail(request->path != NULL, FALSE);
  g_return_val_if_fail(response != NULL, FALSE);

  *response = (PhilatelistHttpResponse) { 0 };

  if (g_strcmp0(request->method, "GET") == 0) {
    if (g_strcmp0(request->path, "/") == 0) {
      set_html_response(response, 200, philatelist_render_public_homepage());
      return TRUE;
    }

    if (g_strcmp0(request->path, "/collections") == 0 || g_str_has_prefix(request->path, "/collections/")) {
      set_html_response(response, 200, philatelist_render_collection_listing());
      return TRUE;
    }

    if (g_strcmp0(request->path, "/admin/login") == 0) {
      set_html_response(response, 200, philatelist_render_admin_login());
      return TRUE;
    }

    if (g_strcmp0(request->path, "/admin") == 0) {
      const gchar *cookie = request_cookie_value(request, "philatelist_session");

      if (config == NULL || cookie == NULL ||
          !philatelist_session_validate(config, cookie, &session_username, &error) ||
          session_username == NULL) {
        g_clear_error(&error);
        g_free(session_username);
        set_redirect_response(response, 303, "/admin/login");
        return TRUE;
      }

      set_html_response(response,
                        200,
                        g_strdup_printf("<!DOCTYPE html><html><body><h1>Admin</h1><p>Welcome, %s</p></body></html>",
                                        session_username));
      g_free(session_username);
      return TRUE;
    }
  }

  if (g_strcmp0(request->method, "POST") == 0 && g_strcmp0(request->path, "/admin/login") == 0) {
    if (config == NULL) {
      set_html_response(response,
                        500,
                        g_strdup("<!DOCTYPE html><html><body><h1>Server Error</h1></body></html>"));
      return TRUE;
    }

    username = request_form_value(request, "username");
    password = request_form_value(request, "password");
    if (username == NULL || password == NULL) {
      g_free(username);
      g_free(password);
      set_html_response(response, 400, philatelist_render_admin_login());
      return TRUE;
    }

    if (!philatelist_auth_authenticate_admin(config, username, password, &authenticated, &error) ||
        !authenticated ||
        !philatelist_session_create_for_admin(config, username, &session_token, &error)) {
      g_clear_error(&error);
      g_free(username);
      g_free(password);
      g_free(session_token);
      set_html_response(response, 401, philatelist_render_admin_login());
      return TRUE;
    }

    set_redirect_response(response, 303, "/admin");
    set_response_header(response,
                        "Set-Cookie",
                        g_strdup_printf("philatelist_session=%s; HttpOnly; Path=/; SameSite=Lax",
                                        session_token));
    g_free(username);
    g_free(password);
    g_free(session_token);
    return TRUE;
  }

  set_html_response(response, 404, g_strdup("<!DOCTYPE html><html><body><h1>Not Found</h1></body></html>"));
  return TRUE;
}

void
philatelist_http_response_clear(PhilatelistHttpResponse *response)
{
  if (response == NULL) {
    return;
  }

  g_clear_pointer(&response->content_type, g_free);
  g_clear_pointer(&response->body, g_free);
  g_clear_pointer(&response->headers, g_hash_table_unref);
  response->status_code = 0;
}

PhilatelistHttpServer *
philatelist_http_server_start(const PhilatelistConfig *config,
                              GError **error)
{
  PhilatelistHttpServer *server = NULL;

  g_return_val_if_fail(config != NULL, NULL);

  server = g_new0(PhilatelistHttpServer, 1);
  server->config = config;
  server->daemon = MHD_start_daemon(MHD_USE_INTERNAL_POLLING_THREAD,
                                    config->http_port,
                                    NULL,
                                    NULL,
                                    &handle_http_request,
                                    server,
                                    MHD_OPTION_END);
  if (server->daemon == NULL) {
    g_set_error(error,
                g_quark_from_static_string("philatelist-http-server-error"),
                1,
                "failed to start HTTP server on port %u",
                config->http_port);
    g_free(server);
    return NULL;
  }

  return server;
}

void
philatelist_http_server_stop(PhilatelistHttpServer *server)
{
  if (server == NULL) {
    return;
  }

  if (server->daemon != NULL) {
    MHD_stop_daemon(server->daemon);
  }

  g_free(server);
}
