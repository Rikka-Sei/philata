#include "philatelist/http_server.h"

#include <microhttpd.h>

#include "philatelist/render.h"
#include "philatelist/routes.h"

struct _PhilatelistHttpServer {
  struct MHD_Daemon *daemon;
};

static void
set_html_response(PhilatelistHttpResponse *response,
                  guint status_code,
                  gchar *body)
{
  response->status_code = status_code;
  response->content_type = g_strdup("text/html; charset=utf-8");
  response->body = body;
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
  PhilatelistHttpResponse response = { 0 };
  struct MHD_Response *mhd_response = NULL;
  enum MHD_Result result = MHD_NO;

  (void) cls;
  (void) connection;
  (void) version;
  (void) upload_data;

  if (*connection_cls == NULL) {
    *connection_cls = GINT_TO_POINTER(1);
    return MHD_YES;
  }

  if (*upload_data_size != 0) {
    *upload_data_size = 0;
    return MHD_YES;
  }

  if (!philatelist_http_dispatch_request(method, url, &response)) {
    return MHD_NO;
  }

  mhd_response = MHD_create_response_from_buffer(response.body != NULL ? strlen(response.body) : 0,
                                                 response.body,
                                                 MHD_RESPMEM_MUST_FREE);
  if (mhd_response == NULL) {
    philatelist_http_response_clear(&response);
    return MHD_NO;
  }

  MHD_add_response_header(mhd_response, "Content-Type", response.content_type);
  result = MHD_queue_response(connection, response.status_code, mhd_response);
  MHD_destroy_response(mhd_response);
  g_free(response.content_type);
  response.content_type = NULL;
  response.body = NULL;

  return result;
}

gboolean
philatelist_http_dispatch_request(const gchar *method,
                                  const gchar *path,
                                  PhilatelistHttpResponse *response)
{
  g_return_val_if_fail(method != NULL, FALSE);
  g_return_val_if_fail(path != NULL, FALSE);
  g_return_val_if_fail(response != NULL, FALSE);

  *response = (PhilatelistHttpResponse) { 0 };

  if (g_strcmp0(method, "GET") == 0) {
    if (g_strcmp0(path, "/") == 0) {
      set_html_response(response, 200, philatelist_render_public_homepage());
      return TRUE;
    }

    if (g_strcmp0(path, "/collections") == 0 || g_str_has_prefix(path, "/collections/")) {
      set_html_response(response, 200, philatelist_render_collection_listing());
      return TRUE;
    }

    if (g_strcmp0(path, "/admin/login") == 0) {
      set_html_response(response, 200, philatelist_render_admin_login());
      return TRUE;
    }

    if (g_strcmp0(path, "/admin") == 0) {
      set_html_response(response, 200,
                        g_strdup("<!DOCTYPE html><html><body><h1>Admin</h1><p>Dashboard coming soon.</p></body></html>"));
      return TRUE;
    }
  }

  if (g_strcmp0(method, "POST") == 0 && g_strcmp0(path, "/admin/login") == 0) {
    set_html_response(response, 501,
                      g_strdup("<!DOCTYPE html><html><body><h1>Not Implemented</h1><p>Admin authentication is not implemented yet.</p></body></html>"));
    return TRUE;
  }

  set_html_response(response, 404,
                    g_strdup("<!DOCTYPE html><html><body><h1>Not Found</h1></body></html>"));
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
  response->status_code = 0;
}

PhilatelistHttpServer *
philatelist_http_server_start(const PhilatelistConfig *config,
                              GError **error)
{
  PhilatelistHttpServer *server = NULL;

  g_return_val_if_fail(config != NULL, NULL);

  server = g_new0(PhilatelistHttpServer, 1);
  server->daemon = MHD_start_daemon(MHD_USE_INTERNAL_POLLING_THREAD,
                                    config->http_port,
                                    NULL,
                                    NULL,
                                    &handle_http_request,
                                    NULL,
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
