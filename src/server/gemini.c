#include "philatelist/gemini_server.h"

#include <gio/gio.h>

#include "philatelist/collection.h"
#include "philatelist/input.h"
#include "philatelist/render.h"
#include "philatelist/search.h"
#include "philatelist/storage.h"
#include "philatelist/stamp.h"
#include "philatelist/tag.h"

struct _PhilatelistGeminiServer {
  const PhilatelistConfig *config;
  GSocketListener *listener;
  GTlsCertificate *certificate;
  GCancellable *cancellable;
  GThread *thread;
};

static void
set_gemini_response(PhilatelistGeminiResponse *response,
                    guint status_code,
                    gchar *meta,
                    gchar *body)
{
  response->status_code = status_code;
  response->meta = meta;
  response->body = body;
}

static gboolean
send_gemini_response(GOutputStream *output,
                     const PhilatelistGeminiResponse *response,
                     GCancellable *cancellable,
                     GError **error)
{
  gchar *header = NULL;
  gsize written = 0;
  gboolean ok = FALSE;

  /* 头部单独写（文本，strlen 安全）；正文按 body_length 写，可携带二进制（图像）。 */
  header = g_strdup_printf("%02u %s\r\n", response->status_code, response->meta);
  ok = g_output_stream_write_all(output, header, strlen(header), &written, cancellable, error);
  g_free(header);

  if (ok && response->body != NULL && response->status_code == 20) {
    gsize body_len = response->body_length > 0 ? response->body_length : strlen(response->body);
    ok = g_output_stream_write_all(output, response->body, body_len, &written, cancellable, error);
  }
  if (ok) {
    ok = g_output_stream_flush(output, cancellable, error);
  }
  return ok;
}

static gpointer
gemini_server_thread(gpointer data)
{
  PhilatelistGeminiServer *server = data;

  while (!g_cancellable_is_cancelled(server->cancellable)) {
    GError *error = NULL;
    GSocket *socket = g_socket_listener_accept_socket(server->listener, NULL, server->cancellable, &error);

    if (socket == NULL) {
      if (error != NULL && !g_error_matches(error, G_IO_ERROR, G_IO_ERROR_CANCELLED)) {
        g_warning("gemini accept failed: %s", error->message);
      }
      g_clear_error(&error);
      continue;
    }

    GSocketConnection *base = g_socket_connection_factory_create_connection(socket);
    GIOStream *tls_stream = NULL;
    GDataInputStream *input = NULL;
    gchar *line = NULL;
    gchar *path = NULL;
    PhilatelistGeminiResponse response = { 0 };

    g_object_unref(socket);

    tls_stream = g_tls_server_connection_new(G_IO_STREAM(base), server->certificate, &error);
    if (tls_stream == NULL) {
      g_warning("gemini tls setup failed: %s", error->message);
      g_clear_error(&error);
      g_object_unref(base);
      continue;
    }

    if (!g_tls_connection_handshake(G_TLS_CONNECTION(tls_stream), server->cancellable, &error)) {
      if (!g_error_matches(error, G_IO_ERROR, G_IO_ERROR_CANCELLED)) {
        g_warning("gemini tls handshake failed: %s", error->message);
      }
      g_clear_error(&error);
      g_io_stream_close(tls_stream, NULL, NULL);
      g_object_unref(tls_stream);
      g_object_unref(base);
      continue;
    }

    input = g_data_input_stream_new(g_io_stream_get_input_stream(tls_stream));
    line = g_data_input_stream_read_line(input, NULL, server->cancellable, &error);
    if (line == NULL) {
      set_gemini_response(&response, 59, g_strdup("Bad Request"), NULL);
      g_clear_error(&error);
    } else if (!philatelist_gemini_parse_request(line, &path, &error)) {
      set_gemini_response(&response, 59, g_strdup("Bad Request"), NULL);
      g_clear_error(&error);
    } else {
      philatelist_gemini_dispatch_path(server->config, path, &response);
    }

    if (!send_gemini_response(g_io_stream_get_output_stream(tls_stream),
                              &response,
                              server->cancellable,
                              &error) &&
        error != NULL &&
        !g_error_matches(error, G_IO_ERROR, G_IO_ERROR_CANCELLED)) {
      g_warning("gemini write failed: %s", error->message);
      g_clear_error(&error);
    }

    philatelist_gemini_response_clear(&response);
    g_free(path);
    g_free(line);
    g_object_unref(input);
    g_io_stream_close(tls_stream, NULL, NULL);
    g_object_unref(tls_stream);
    g_object_unref(base);
  }

  return NULL;
}

GQuark
philatelist_gemini_error_quark(void)
{
  return g_quark_from_static_string("philatelist-gemini-error");
}

gboolean
philatelist_gemini_parse_request(const gchar *request_line,
                                 gchar **path,
                                 GError **error)
{
  gchar *trimmed = NULL;
  GUri *uri = NULL;
  const gchar *uri_path = NULL;

  g_return_val_if_fail(path != NULL, FALSE);

  *path = NULL;

  if (request_line == NULL || !g_utf8_validate(request_line, -1, NULL)) {
    g_set_error(error,
                PHILATELIST_GEMINI_ERROR,
                PHILATELIST_GEMINI_ERROR_INVALID_URI,
                "gemini request must be valid UTF-8");
    return FALSE;
  }

  trimmed = g_strdup(request_line);
  g_strchomp(trimmed);
  uri = g_uri_parse(trimmed, G_URI_FLAGS_NONE, NULL);
  if (uri == NULL) {
    g_set_error(error,
                PHILATELIST_GEMINI_ERROR,
                PHILATELIST_GEMINI_ERROR_INVALID_URI,
                "invalid gemini URI");
    g_free(trimmed);
    return FALSE;
  }

  if (g_strcmp0(g_uri_get_scheme(uri), "gemini") != 0) {
    g_set_error(error,
                PHILATELIST_GEMINI_ERROR,
                PHILATELIST_GEMINI_ERROR_INVALID_SCHEME,
                "URI scheme must be gemini");
    g_uri_unref(uri);
    g_free(trimmed);
    return FALSE;
  }

  uri_path = g_uri_get_path(uri);
  *path = g_strdup(uri_path != NULL && uri_path[0] != '\0' ? uri_path : "/");

  g_uri_unref(uri);
  g_free(trimmed);
  return TRUE;
}

gboolean
philatelist_gemini_parse_search_query(const gchar *path,
                                      gchar **query,
                                      GError **error)
{
  g_return_val_if_fail(query != NULL, FALSE);
  *query = NULL;

  if (path == NULL || !g_str_has_prefix(path, "/search/") || strlen(path) <= strlen("/search/")) {
    g_set_error(error,
                PHILATELIST_GEMINI_ERROR,
                PHILATELIST_GEMINI_ERROR_INVALID_URI,
                "invalid gemini search path");
    return FALSE;
  }

  *query = g_uri_unescape_string(path + strlen("/search/"), NULL);
  return *query != NULL;
}

/* 按文件扩展名推断图像 MIME（供 Gemini /media/ 返回二进制图像）。 */
static const gchar *
gemini_media_mime(const gchar *path)
{
  if (g_str_has_suffix(path, ".png")) return "image/png";
  if (g_str_has_suffix(path, ".jpg") || g_str_has_suffix(path, ".jpeg")) return "image/jpeg";
  if (g_str_has_suffix(path, ".webp")) return "image/webp";
  if (g_str_has_suffix(path, ".gif")) return "image/gif";
  return "application/octet-stream";
}

gboolean
philatelist_gemini_dispatch_path(const PhilatelistConfig *config,
                                 const gchar *path,
                                 PhilatelistGeminiResponse *response)
{
  g_return_val_if_fail(path != NULL, FALSE);
  g_return_val_if_fail(response != NULL, FALSE);

  *response = (PhilatelistGeminiResponse) { 0 };

  if (g_strcmp0(path, "/") == 0) {
    set_gemini_response(response,
                        20,
                        g_strdup("text/gemini; charset=utf-8"),
                        philatelist_render_gemini_homepage());
    return TRUE;
  }

  /* 媒体（图像）：仅公开收藏的图像对外提供；私有图像返回 51，避免泄露存在性。
   * storage 层做路径校验防目录穿越，返回二进制图像主体。 */
  if (g_str_has_prefix(path, "/media/")) {
    const gchar *relpath = path + strlen("/media/");
    gboolean found = FALSE;
    gboolean is_public = FALSE;
    guint8 *data = NULL;
    gsize data_len = 0;

    if (config != NULL && relpath[0] != '\0' &&
        philatelist_stamp_image_visibility(config, relpath, &found, &is_public, NULL, NULL) &&
        found && is_public &&
        philatelist_storage_read_image(config, relpath, &data, &data_len, NULL)) {
      response->status_code = 20;
      response->meta = g_strdup(gemini_media_mime(relpath));
      response->body = (gchar *) data;
      response->body_length = data_len;
    } else {
      set_gemini_response(response, 51, g_strdup("Not Found"), NULL);
    }
    return TRUE;
  }

  if (g_strcmp0(path, "/collections") == 0) {
    GPtrArray *collections = config != NULL ? philatelist_collection_list_public(config, NULL) : NULL;
    set_gemini_response(response,
                        20,
                        g_strdup("text/gemini; charset=utf-8"),
                        collections != NULL
                          ? philatelist_render_gemini_collection_listing_with_items(collections)
                          : philatelist_render_gemini_collection_listing());
    if (collections != NULL) {
      g_ptr_array_unref(collections);
    }
    return TRUE;
  }

  if (g_strcmp0(path, "/tags") == 0) {
    GPtrArray *tags = config != NULL ? philatelist_tag_list_all(config, NULL) : NULL;
    set_gemini_response(response,
                        20,
                        g_strdup("text/gemini; charset=utf-8"),
                        tags != NULL
                          ? philatelist_render_gemini_tag_listing(tags)
                          : g_strdup("# Tags\n"));
    if (tags != NULL) {
      g_ptr_array_unref(tags);
    }
    return TRUE;
  }

  if (g_str_has_prefix(path, "/search/")) {
    gchar *query = NULL;
    PhilatelistSearchResults *results = NULL;
    GError *error = NULL;

    if (config != NULL &&
        philatelist_gemini_parse_search_query(path, &query, &error) &&
        philatelist_search_public(config, query, 1, 0, &results, &error) &&
        results != NULL) {
      set_gemini_response(response,
                          20,
                          g_strdup("text/gemini; charset=utf-8"),
                          philatelist_render_gemini_search_results(results));
      philatelist_search_results_free(results);
    } else {
      g_clear_error(&error);
      set_gemini_response(response, 59, g_strdup("Bad Request"), NULL);
    }

    g_free(query);
    return TRUE;
  }

  if (g_str_has_prefix(path, "/tags/")) {
    const gchar *rest = path + strlen("/tags/");
    const gchar *slash = strchr(rest, '/');
    gchar *category = NULL;
    PhilatelistTag *tag = NULL;
    GPtrArray *stamps = NULL;

    if (slash == NULL || slash == rest || slash[1] == '\0') {
      set_gemini_response(response, 51, g_strdup("Not Found"), NULL);
      return TRUE;
    }

    category = g_strndup(rest, slash - rest);
    if (config != NULL &&
        philatelist_tag_find(config, category, slash + 1, &tag, NULL) &&
        tag != NULL) {
      stamps = philatelist_tag_list_public_stamps(config, tag->category, tag->value, NULL);
      set_gemini_response(response,
                          20,
                          g_strdup("text/gemini; charset=utf-8"),
                          philatelist_render_gemini_tag_detail(tag, stamps));
      if (stamps != NULL) {
        g_ptr_array_unref(stamps);
      }
      philatelist_tag_free(tag);
    } else {
      set_gemini_response(response, 51, g_strdup("Not Found"), NULL);
    }
    g_free(category);
    return TRUE;
  }

  if (g_str_has_prefix(path, "/collections/")) {
    PhilatelistCollection *collection = NULL;
    GPtrArray *stamps = NULL;
    const gchar *slug = path + strlen("/collections/");

    if (config != NULL &&
        philatelist_collection_get_public_by_slug(config, slug, &collection, NULL) &&
        collection != NULL) {
      stamps = philatelist_stamp_list_for_collection(config, collection->id, NULL);
      set_gemini_response(response,
                          20,
                          g_strdup("text/gemini; charset=utf-8"),
                          philatelist_render_gemini_collection_detail_with_stamps(collection, stamps));
      if (stamps != NULL) {
        g_ptr_array_unref(stamps);
      }
      philatelist_collection_free(collection);
    } else {
      set_gemini_response(response, 51, g_strdup("Not Found"), NULL);
    }
    return TRUE;
  }

  if (g_str_has_prefix(path, "/stamps/")) {
    guint64 stamp_id = 0;
    PhilatelistStamp *stamp = NULL;
    PhilatelistCollection *collection = NULL;
    GError *error = NULL;

    if (!philatelist_input_parse_uint64(path + strlen("/stamps/"), &stamp_id, &error) ||
        config == NULL ||
        !philatelist_stamp_get_public_by_id(config, (gint64) stamp_id, &stamp, &error) ||
        stamp == NULL) {
      g_clear_error(&error);
      philatelist_stamp_free(stamp);
      set_gemini_response(response, 51, g_strdup("Not Found"), NULL);
      return TRUE;
    }

    if (!philatelist_collection_get_by_id(config, stamp->collection_id, &collection, &error)) {
      g_clear_error(&error);
    }

    set_gemini_response(response,
                        20,
                        g_strdup("text/gemini; charset=utf-8"),
                        philatelist_render_gemini_stamp_detail(collection, stamp));
    philatelist_collection_free(collection);
    philatelist_stamp_free(stamp);
    return TRUE;
  }

  if (g_strcmp0(path, "/stamps") == 0 || g_str_has_prefix(path, "/stamps/")) {
    set_gemini_response(response,
                        20,
                        g_strdup("text/gemini; charset=utf-8"),
                        philatelist_render_gemini_stamp_listing());
    return TRUE;
  }

  set_gemini_response(response, 51, g_strdup("Not Found"), NULL);
  return TRUE;
}

void
philatelist_gemini_response_clear(PhilatelistGeminiResponse *response)
{
  if (response == NULL) {
    return;
  }

  g_clear_pointer(&response->meta, g_free);
  g_clear_pointer(&response->body, g_free);
  response->status_code = 0;
}

PhilatelistGeminiServer *
philatelist_gemini_server_start(const PhilatelistConfig *config,
                                GError **error)
{
  PhilatelistGeminiServer *server = NULL;
  GInetAddress *inet_address = NULL;
  GSocketAddress *socket_address = NULL;

  g_return_val_if_fail(config != NULL, NULL);

  server = g_new0(PhilatelistGeminiServer, 1);
  server->config = config;
  server->listener = g_socket_listener_new();
  server->cancellable = g_cancellable_new();
  server->certificate = g_tls_certificate_new_from_files(config->tls_cert_file,
                                                         config->tls_key_file,
                                                         error);
  if (server->certificate == NULL) {
    philatelist_gemini_server_stop(server);
    return NULL;
  }

  inet_address = g_inet_address_new_from_string(config->gemini_listen);
  if (inet_address == NULL) {
    inet_address = g_inet_address_new_any(G_SOCKET_FAMILY_IPV4);
  }

  socket_address = g_inet_socket_address_new(inet_address, config->gemini_port);
  if (!g_socket_listener_add_address(server->listener,
                                     socket_address,
                                     G_SOCKET_TYPE_STREAM,
                                     G_SOCKET_PROTOCOL_TCP,
                                     NULL,
                                     NULL,
                                     error)) {
    g_object_unref(socket_address);
    g_object_unref(inet_address);
    philatelist_gemini_server_stop(server);
    return NULL;
  }

  g_object_unref(socket_address);
  g_object_unref(inet_address);

  server->thread = g_thread_new("philatelist-gemini", gemini_server_thread, server);
  return server;
}

void
philatelist_gemini_server_stop(PhilatelistGeminiServer *server)
{
  if (server == NULL) {
    return;
  }

  if (server->cancellable != NULL) {
    g_cancellable_cancel(server->cancellable);
  }

  if (server->listener != NULL) {
    g_socket_listener_close(server->listener);
  }

  if (server->thread != NULL) {
    g_thread_join(server->thread);
  }

  g_clear_object(&server->listener);
  g_clear_object(&server->certificate);
  g_clear_object(&server->cancellable);
  g_free(server);
}
