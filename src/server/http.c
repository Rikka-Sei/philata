#include "philatelist/http_server.h"

#include <microhttpd.h>

#include <glib/gstdio.h>

#include "philatelist/auth.h"
#include "philatelist/collection.h"
#include "philatelist/input.h"
#include "philatelist/render.h"
#include "philatelist/search.h"
#include "philatelist/share.h"
#include "philatelist/session.h"
#include "philatelist/stamp.h"
#include "philatelist/storage.h"
#include "philatelist/tag.h"

typedef struct {
  GHashTable *form_fields;
  GHashTable *query_params;
  GHashTable *file_fields;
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

PhilatelistHttpUpload *
philatelist_http_upload_new(const gchar *filename,
                            const gchar *content_type,
                            const guint8 *data,
                            gsize data_len)
{
  PhilatelistHttpUpload *upload = g_new0(PhilatelistHttpUpload, 1);

  upload->filename = g_strdup(filename != NULL ? filename : "");
  upload->content_type = g_strdup(content_type != NULL ? content_type : "");
  upload->data = g_byte_array_new();
  if (data != NULL && data_len > 0) {
    g_byte_array_append(upload->data, data, data_len);
  }

  return upload;
}

void
philatelist_http_upload_free(PhilatelistHttpUpload *upload)
{
  if (upload == NULL) {
    return;
  }

  g_free(upload->filename);
  g_free(upload->content_type);
  if (upload->data != NULL) {
    g_byte_array_unref(upload->data);
  }
  g_free(upload);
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
  PhilatelistHttpUpload *upload = NULL;

  (void) kind;
  (void) transfer_encoding;
  (void) off;

  if (key == NULL || size == 0) {
    return MHD_YES;
  }

  if (filename != NULL && filename[0] != '\0') {
    upload = g_hash_table_lookup(state->file_fields, key);
    if (upload == NULL) {
      upload = philatelist_http_upload_new(filename, content_type, NULL, 0);
      g_hash_table_replace(state->file_fields, g_strdup(key), upload);
    }
    g_byte_array_append(upload->data, (const guint8 *) data, size);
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
    state->query_params = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, g_free);
    state->file_fields = g_hash_table_new_full(g_str_hash,
                                               g_str_equal,
                                               g_free,
                                               (GDestroyNotify) philatelist_http_upload_free);
    MHD_get_connection_values(connection, MHD_GET_ARGUMENT_KIND, &collect_query_param, state);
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
  request.query_params = state->query_params;
  request.file_fields = state->file_fields;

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

static const gchar *
request_query_value(const PhilatelistHttpRequest *request,
                    const gchar *key)
{
  if (request->query_params == NULL) {
    return NULL;
  }

  return g_hash_table_lookup(request->query_params, key);
}

static PhilatelistHttpUpload *
request_file_value(const PhilatelistHttpRequest *request,
                   const gchar *key)
{
  if (request->file_fields == NULL) {
    return NULL;
  }

  return g_hash_table_lookup(request->file_fields, key);
}

static gboolean
request_checkbox_enabled(const PhilatelistHttpRequest *request,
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

static gboolean
request_session_username(const PhilatelistConfig *config,
                         const PhilatelistHttpRequest *request,
                         gchar **session_username)
{
  const gchar *cookie = request_cookie_value(request, "philatelist_session");
  GError *error = NULL;

  *session_username = NULL;

  if (config == NULL || cookie == NULL) {
    return FALSE;
  }

  if (!philatelist_session_validate(config, cookie, session_username, &error)) {
    g_clear_error(&error);
    g_free(*session_username);
    *session_username = NULL;
    return FALSE;
  }

  return *session_username != NULL;
}

static gboolean
request_authenticated_admin(const PhilatelistConfig *config,
                            const PhilatelistHttpRequest *request,
                            gchar **session_username,
                            gchar **session_token)
{
  const gchar *cookie = NULL;

  g_return_val_if_fail(session_username != NULL, FALSE);
  g_return_val_if_fail(session_token != NULL, FALSE);

  *session_username = NULL;
  *session_token = NULL;

  cookie = request_cookie_value(request, "philatelist_session");
  if (cookie == NULL) {
    return FALSE;
  }

  if (!request_session_username(config, request, session_username)) {
    return FALSE;
  }

  *session_token = g_strdup(cookie);
  return TRUE;
}

static gboolean
request_csrf_token_matches_session(const PhilatelistHttpRequest *request,
                                   const gchar *session_token)
{
  gchar *form_token = NULL;
  gboolean matches = FALSE;

  if (session_token == NULL) {
    return FALSE;
  }

  form_token = request_form_value(request, "csrf_token");
  matches = form_token != NULL && g_strcmp0(form_token, session_token) == 0;
  g_free(form_token);
  return matches;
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
  gchar *csrf_token = NULL;
  GError *error = NULL;

  g_return_val_if_fail(request != NULL, FALSE);
  g_return_val_if_fail(request->method != NULL, FALSE);
  g_return_val_if_fail(request->path != NULL, FALSE);
  g_return_val_if_fail(response != NULL, FALSE);

  *response = (PhilatelistHttpResponse) { 0 };

  if (g_strcmp0(request->method, "GET") == 0) {
    if (g_strcmp0(request->path, "/") == 0) {
      GPtrArray *collections = config != NULL ? philatelist_collection_list_public(config, &error) : NULL;
      set_html_response(response,
                        200,
                        collections != NULL
                          ? philatelist_render_public_homepage_with_collections(collections)
                          : philatelist_render_public_homepage());
      if (collections != NULL) {
        g_ptr_array_unref(collections);
      } else {
        g_clear_error(&error);
      }
      return TRUE;
    }

    if (g_strcmp0(request->path, "/collections") == 0) {
      GPtrArray *collections = config != NULL ? philatelist_collection_list_public(config, &error) : NULL;
      set_html_response(response,
                        200,
                        collections != NULL
                          ? philatelist_render_collection_listing_with_items(collections)
                          : philatelist_render_collection_listing());
      if (collections != NULL) {
        g_ptr_array_unref(collections);
      } else {
        g_clear_error(&error);
      }
      return TRUE;
    }

    if (g_strcmp0(request->path, "/search") == 0) {
      const gchar *query = request_query_value(request, "q");
      PhilatelistSearchResults *results = NULL;

      if (config != NULL &&
          query != NULL &&
          philatelist_search_public(config, query, &results, &error) &&
          results != NULL) {
        set_html_response(response, 200, philatelist_render_search_results(results));
        philatelist_search_results_free(results);
      } else if (query == NULL || query[0] == '\0') {
        set_html_response(response, 200, g_strdup("<!DOCTYPE html><html><body><h1>Search</h1><p>请输入查询词。</p></body></html>"));
      } else {
        g_clear_error(&error);
        set_html_response(response, 400, g_strdup("<!DOCTYPE html><html><body><h1>Search</h1><p>查询无效。</p></body></html>"));
      }
      return TRUE;
    }

    if (g_strcmp0(request->path, "/tags") == 0) {
      GPtrArray *tags = config != NULL ? philatelist_tag_list_all(config, &error) : NULL;
      set_html_response(response,
                        200,
                        tags != NULL
                          ? philatelist_render_tag_listing(tags)
                          : g_strdup("<!DOCTYPE html><html><body><h1>Tags</h1></body></html>"));
      if (tags != NULL) {
        g_ptr_array_unref(tags);
      } else {
        g_clear_error(&error);
      }
      return TRUE;
    }

    if (g_str_has_prefix(request->path, "/tags/")) {
      const gchar *rest = request->path + strlen("/tags/");
      const gchar *slash = strchr(rest, '/');
      gchar *category = NULL;
      PhilatelistTag *tag = NULL;
      GPtrArray *stamps = NULL;

      if (slash == NULL || slash == rest || slash[1] == '\0') {
        set_html_response(response, 404, g_strdup("<!DOCTYPE html><html><body><h1>Not Found</h1></body></html>"));
        return TRUE;
      }

      category = g_strndup(rest, slash - rest);
      if (config != NULL &&
          philatelist_tag_find(config, category, slash + 1, &tag, &error) &&
          tag != NULL) {
        stamps = philatelist_tag_list_public_stamps(config, tag->category, tag->value, &error);
        set_html_response(response, 200, philatelist_render_tag_detail(tag, stamps));
        if (stamps != NULL) {
          g_ptr_array_unref(stamps);
        } else {
          g_clear_error(&error);
        }
        philatelist_tag_free(tag);
      } else {
        g_clear_error(&error);
        set_html_response(response, 404, g_strdup("<!DOCTYPE html><html><body><h1>Not Found</h1></body></html>"));
      }
      g_free(category);
      return TRUE;
    }

    if (g_str_has_prefix(request->path, "/collections/")) {
      PhilatelistCollection *collection = NULL;
      GPtrArray *stamps = NULL;
      const gchar *slug = request->path + strlen("/collections/");

      if (config != NULL &&
          philatelist_collection_get_public_by_slug(config, slug, &collection, &error) &&
          collection != NULL) {
        stamps = philatelist_stamp_list_for_collection(config, collection->id, &error);
        set_html_response(response,
                          200,
                          philatelist_render_collection_detail_with_stamps(collection, stamps));
        if (stamps != NULL) {
          g_ptr_array_unref(stamps);
        } else {
          g_clear_error(&error);
        }
        philatelist_collection_free(collection);
      } else {
        g_clear_error(&error);
        set_html_response(response, 404, g_strdup("<!DOCTYPE html><html><body><h1>Not Found</h1></body></html>"));
      }
      return TRUE;
    }

    if (g_str_has_prefix(request->path, "/stamps/")) {
      const gchar *id_text = request->path + strlen("/stamps/");
      guint64 stamp_id = 0;
      PhilatelistStamp *stamp = NULL;
      PhilatelistCollection *collection = NULL;

      if (!philatelist_input_parse_uint64(id_text, &stamp_id, &error) ||
          config == NULL ||
          !philatelist_stamp_get_public_by_id(config, (gint64) stamp_id, &stamp, &error) ||
          stamp == NULL) {
        g_clear_error(&error);
        set_html_response(response, 404, g_strdup("<!DOCTYPE html><html><body><h1>Not Found</h1></body></html>"));
        philatelist_stamp_free(stamp);
        return TRUE;
      }

      if (!philatelist_collection_get_by_id(config, stamp->collection_id, &collection, &error)) {
        g_clear_error(&error);
      }
      set_html_response(response, 200, philatelist_render_stamp_detail(collection, stamp));
      philatelist_collection_free(collection);
      philatelist_stamp_free(stamp);
      return TRUE;
    }

    if (g_str_has_prefix(request->path, "/share/")) {
      const gchar *share_token = request->path + strlen("/share/");
      gint64 collection_id = 0;

      if (config != NULL &&
          share_token[0] != '\0' &&
          philatelist_share_lookup_collection_id(config, share_token, &collection_id, &error) &&
          collection_id != 0) {
        set_html_response(response,
                          200,
                          philatelist_render_share_password_form(request->path, NULL));
      } else {
        g_clear_error(&error);
        set_html_response(response, 404, g_strdup("<!DOCTYPE html><html><body><h1>Not Found</h1></body></html>"));
      }
      return TRUE;
    }

    if (g_strcmp0(request->path, "/admin/login") == 0) {
      set_html_response(response, 200, philatelist_render_admin_login());
      return TRUE;
    }

    if (g_strcmp0(request->path, "/admin") == 0) {
      GPtrArray *collections = NULL;

      if (!request_session_username(config, request, &session_username)) {
        set_redirect_response(response, 303, "/admin/login");
        return TRUE;
      }

      collections = philatelist_collection_list_all(config, &error);
      set_html_response(response,
                        200,
                        collections != NULL
                          ? philatelist_render_admin_dashboard(collections,
                                                               request_cookie_value(request, "philatelist_session"))
                          : g_strdup_printf("<!DOCTYPE html><html><body><h1>Admin</h1><p>Welcome, %s</p></body></html>",
                                            session_username));
      if (collections != NULL) {
        g_ptr_array_unref(collections);
      } else {
        g_clear_error(&error);
      }
      g_free(session_username);
      return TRUE;
    }

    if (g_strcmp0(request->path, "/admin/collections/new") == 0) {
      if (!request_session_username(config, request, &session_username)) {
        set_redirect_response(response, 303, "/admin/login");
        return TRUE;
      }

      set_html_response(response,
                        200,
                        philatelist_render_admin_collection_form(NULL,
                                                                 NULL,
                                                                 NULL,
                                                                 NULL,
                                                                 TRUE,
                                                                 request_cookie_value(request, "philatelist_session")));
      g_free(session_username);
      return TRUE;
    }

    if (g_str_has_prefix(request->path, "/admin/collections/") &&
        g_str_has_suffix(request->path, "/edit")) {
      const gchar *slug_start = request->path + strlen("/admin/collections/");
      gsize slug_length = strlen(request->path) - strlen("/admin/collections/") - strlen("/edit");
      gchar *slug = g_strndup(slug_start, slug_length);
      PhilatelistCollection *collection = NULL;

      if (!request_session_username(config, request, &session_username)) {
        g_free(slug);
        set_redirect_response(response, 303, "/admin/login");
        return TRUE;
      }

      if (config != NULL &&
          philatelist_collection_get_by_slug(config, slug, &collection, &error) &&
          collection != NULL) {
        set_html_response(response,
                          200,
                          philatelist_render_admin_collection_edit_form(collection,
                                                                        NULL,
                                                                        request_cookie_value(request, "philatelist_session")));
        philatelist_collection_free(collection);
      } else {
        g_clear_error(&error);
        set_html_response(response, 404, g_strdup("<!DOCTYPE html><html><body><h1>Not Found</h1></body></html>"));
      }

      g_free(session_username);
      g_free(slug);
      return TRUE;
    }

    if (g_str_has_prefix(request->path, "/admin/collections/") &&
        g_str_has_suffix(request->path, "/history")) {
      const gchar *slug_start = request->path + strlen("/admin/collections/");
      gsize slug_length = strlen(request->path) - strlen("/admin/collections/") - strlen("/history");
      gchar *slug = g_strndup(slug_start, slug_length);
      PhilatelistCollection *collection = NULL;
      GPtrArray *revisions = NULL;

      if (!request_session_username(config, request, &session_username)) {
        g_free(slug);
        set_redirect_response(response, 303, "/admin/login");
        return TRUE;
      }

      if (config != NULL &&
          philatelist_collection_get_by_slug(config, slug, &collection, &error) &&
          collection != NULL) {
        revisions = philatelist_collection_revision_list(config, slug, &error);
        if (revisions != NULL) {
          set_html_response(response,
                            200,
                            philatelist_render_admin_collection_history(collection,
                                                                        revisions,
                                                                        request_cookie_value(request, "philatelist_session")));
          g_ptr_array_unref(revisions);
        } else {
          g_clear_error(&error);
          set_html_response(response, 500, g_strdup("<!DOCTYPE html><html><body><h1>Server Error</h1></body></html>"));
        }
        philatelist_collection_free(collection);
      } else {
        g_clear_error(&error);
        set_html_response(response, 404, g_strdup("<!DOCTYPE html><html><body><h1>Not Found</h1></body></html>"));
      }

      g_free(session_username);
      g_free(slug);
      return TRUE;
    }

    if (g_str_has_prefix(request->path, "/admin/collections/") &&
        g_str_has_suffix(request->path, "/shares/new")) {
      const gchar *slug_start = request->path + strlen("/admin/collections/");
      gsize slug_length = strlen(request->path) - strlen("/admin/collections/") - strlen("/shares/new");
      gchar *slug = g_strndup(slug_start, slug_length);
      PhilatelistCollection *collection = NULL;

      if (!request_session_username(config, request, &session_username)) {
        g_free(slug);
        set_redirect_response(response, 303, "/admin/login");
        return TRUE;
      }

      if (config != NULL &&
          philatelist_collection_get_by_slug(config, slug, &collection, &error) &&
          collection != NULL) {
        set_html_response(response,
                          200,
                          philatelist_render_admin_share_form(collection,
                                                              NULL,
                                                              request_cookie_value(request, "philatelist_session")));
        philatelist_collection_free(collection);
      } else {
        g_clear_error(&error);
        set_html_response(response, 404, g_strdup("<!DOCTYPE html><html><body><h1>Not Found</h1></body></html>"));
      }

      g_free(session_username);
      g_free(slug);
      return TRUE;
    }

    if (g_str_has_prefix(request->path, "/admin/collections/") &&
        g_str_has_suffix(request->path, "/stamps/new")) {
      const gchar *slug_start = request->path + strlen("/admin/collections/");
      gsize slug_length = strlen(request->path) - strlen("/admin/collections/") - strlen("/stamps/new");
      gchar *slug = g_strndup(slug_start, slug_length);
      PhilatelistCollection *collection = NULL;

      if (!request_session_username(config, request, &session_username)) {
        g_free(slug);
        set_redirect_response(response, 303, "/admin/login");
        return TRUE;
      }

      if (config != NULL &&
          philatelist_collection_get_by_slug(config, slug, &collection, &error) &&
          collection != NULL) {
        set_html_response(response,
                          200,
                          philatelist_render_admin_stamp_form(collection,
                                                              NULL,
                                                              NULL,
                                                              NULL,
                                                              NULL,
                                                              request_cookie_value(request, "philatelist_session")));
        philatelist_collection_free(collection);
      } else {
        g_clear_error(&error);
        set_html_response(response, 404, g_strdup("<!DOCTYPE html><html><body><h1>Not Found</h1></body></html>"));
      }

      g_free(session_username);
      g_free(slug);
      return TRUE;
    }

    if (g_str_has_prefix(request->path, "/admin/stamps/") &&
        g_str_has_suffix(request->path, "/tags/new")) {
      guint64 stamp_id = 0;
      gchar *id_text = g_strndup(request->path + strlen("/admin/stamps/"),
                                 strlen(request->path) - strlen("/admin/stamps/") - strlen("/tags/new"));
      PhilatelistStamp *stamp = NULL;

      if (!request_session_username(config, request, &session_username)) {
        g_free(id_text);
        set_redirect_response(response, 303, "/admin/login");
        return TRUE;
      }

      if (philatelist_input_parse_uint64(id_text, &stamp_id, &error) &&
          config != NULL &&
          philatelist_stamp_get_by_id(config, (gint64) stamp_id, &stamp, &error) &&
          stamp != NULL) {
        set_html_response(response,
                          200,
                          philatelist_render_admin_tag_form(stamp,
                                                            NULL,
                                                            NULL,
                                                            NULL,
                                                            request_cookie_value(request, "philatelist_session")));
        philatelist_stamp_free(stamp);
      } else {
        g_clear_error(&error);
        set_html_response(response, 404, g_strdup("<!DOCTYPE html><html><body><h1>Not Found</h1></body></html>"));
      }

      g_free(session_username);
      g_free(id_text);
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

  if (g_strcmp0(request->method, "POST") == 0 &&
      g_str_has_prefix(request->path, "/share/")) {
    const gchar *share_token = request->path + strlen("/share/");
    gchar *password = NULL;
    gboolean authenticated_share = FALSE;
    gint64 collection_id = 0;
    PhilatelistCollection *collection = NULL;
    GPtrArray *stamps = NULL;

    password = request_form_value(request, "password");
    if (config != NULL &&
        share_token[0] != '\0' &&
        password != NULL &&
        philatelist_share_authenticate_collection_link(config,
                                                       share_token,
                                                       password,
                                                       &authenticated_share,
                                                       &collection_id,
                                                       &error) &&
        collection_id != 0 &&
        authenticated_share &&
        philatelist_collection_get_by_id(config, collection_id, &collection, &error) &&
        collection != NULL) {
      stamps = philatelist_stamp_list_for_collection(config, collection_id, &error);
      if (stamps != NULL) {
        set_html_response(response, 200, philatelist_render_shared_collection_detail(collection, stamps));
        g_ptr_array_unref(stamps);
      } else {
        g_clear_error(&error);
        set_html_response(response, 500, g_strdup("<!DOCTYPE html><html><body><h1>Server Error</h1></body></html>"));
      }
      philatelist_collection_free(collection);
    } else if (collection_id != 0) {
      g_clear_error(&error);
      set_html_response(response, 401, philatelist_render_share_password_form(request->path, "密码错误"));
    } else {
      g_clear_error(&error);
      set_html_response(response, 404, g_strdup("<!DOCTYPE html><html><body><h1>Not Found</h1></body></html>"));
    }

    g_free(password);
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
      set_html_response(response, 403, g_strdup("<!DOCTYPE html><html><body><h1>Forbidden</h1><p>CSRF token invalid.</p></body></html>"));
      g_free(session_username);
      g_free(csrf_token);
      g_free(id_text);
      return TRUE;
    }

    if (!philatelist_input_parse_uint64(id_text, &revision_id, &error) ||
        !philatelist_collection_restore_revision(config, (gint64) revision_id, &restored, &error)) {
      g_clear_error(&error);
      set_html_response(response, 400, g_strdup("<!DOCTYPE html><html><body><h1>Bad Request</h1></body></html>"));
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
      g_str_has_suffix(request->path, "/shares")) {
    const gchar *slug_start = request->path + strlen("/admin/collections/");
    gsize slug_length = strlen(request->path) - strlen("/admin/collections/") - strlen("/shares");
    gchar *slug = g_strndup(slug_start, slug_length);
    PhilatelistCollection *collection = NULL;
    gchar *share_password = NULL;
    gchar *share_token = NULL;
    gchar *share_path = NULL;

    if (!request_authenticated_admin(config, request, &session_username, &csrf_token)) {
      g_free(slug);
      set_redirect_response(response, 303, "/admin/login");
      return TRUE;
    }

    if (!request_csrf_token_matches_session(request, csrf_token)) {
      set_html_response(response, 403, g_strdup("<!DOCTYPE html><html><body><h1>Forbidden</h1><p>CSRF token invalid.</p></body></html>"));
      g_free(session_username);
      g_free(csrf_token);
      g_free(slug);
      return TRUE;
    }

    share_password = request_form_value(request, "password");
    if (config != NULL &&
        philatelist_collection_get_by_slug(config, slug, &collection, &error) &&
        collection != NULL &&
        share_password != NULL &&
        philatelist_share_create_collection_link(config,
                                                collection->id,
                                                share_password,
                                                &share_token,
                                                &error) &&
        share_token != NULL) {
      share_path = g_strdup_printf("/share/%s", share_token);
      set_html_response(response, 200, philatelist_render_admin_share_created(collection, share_path));
    } else {
      const gchar *message = error != NULL ? error->message : "invalid share request";
      if (collection != NULL) {
        set_html_response(response, 400, philatelist_render_admin_share_form(collection, message, csrf_token));
      } else {
        set_html_response(response, 404, g_strdup("<!DOCTYPE html><html><body><h1>Not Found</h1></body></html>"));
      }
      g_clear_error(&error);
    }

    philatelist_collection_free(collection);
    g_free(session_username);
    g_free(csrf_token);
    g_free(slug);
    g_free(share_password);
    g_free(share_token);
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
    PhilatelistCollection *collection = NULL;

    if (!request_authenticated_admin(config, request, &session_username, &csrf_token)) {
      g_free(current_slug);
      set_redirect_response(response, 303, "/admin/login");
      return TRUE;
    }

    if (!request_csrf_token_matches_session(request, csrf_token)) {
      set_html_response(response, 403, g_strdup("<!DOCTYPE html><html><body><h1>Forbidden</h1><p>CSRF token invalid.</p></body></html>"));
      g_free(session_username);
      g_free(csrf_token);
      g_free(current_slug);
      return TRUE;
    }

    new_slug = request_form_value(request, "slug");
    title = request_form_value(request, "title");
    description = request_form_value(request, "description");

    if (config != NULL &&
        philatelist_collection_get_by_slug(config, current_slug, &collection, &error) &&
        collection != NULL &&
        new_slug != NULL &&
        title != NULL &&
        philatelist_collection_update(config,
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
        set_html_response(response, 404, g_strdup("<!DOCTYPE html><html><body><h1>Not Found</h1></body></html>"));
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
                          g_error_matches(error, PHILATELIST_COLLECTION_ERROR, PHILATELIST_COLLECTION_ERROR_ALREADY_EXISTS)
                            ? 409
                            : 400,
                          philatelist_render_admin_collection_edit_form(collection,
                                                                        message,
                                                                        csrf_token));
        g_clear_error(&error);
      }
    }

    philatelist_collection_free(collection);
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
    PhilatelistCollection *collection = NULL;
    GPtrArray *stamps = NULL;
    gboolean deleted = FALSE;

    if (!request_authenticated_admin(config, request, &session_username, &csrf_token)) {
      g_free(slug);
      set_redirect_response(response, 303, "/admin/login");
      return TRUE;
    }

    if (!request_csrf_token_matches_session(request, csrf_token)) {
      set_html_response(response, 403, g_strdup("<!DOCTYPE html><html><body><h1>Forbidden</h1><p>CSRF token invalid.</p></body></html>"));
      g_free(session_username);
      g_free(csrf_token);
      g_free(slug);
      return TRUE;
    }

    if (config != NULL &&
        philatelist_collection_get_by_slug(config, slug, &collection, &error) &&
        collection != NULL) {
      stamps = philatelist_stamp_list_for_collection(config, collection->id, &error);
      g_clear_error(&error);
    } else {
      g_clear_error(&error);
    }

    if (!philatelist_collection_delete(config, slug, &deleted, &error)) {
      g_clear_error(&error);
      set_html_response(response, 500, g_strdup("<!DOCTYPE html><html><body><h1>Server Error</h1></body></html>"));
    } else {
      if (deleted && stamps != NULL) {
        for (guint i = 0; i < stamps->len; i++) {
          PhilatelistStamp *stamp = g_ptr_array_index(stamps, i);
          if (stamp != NULL && stamp->image_path != NULL && stamp->image_path[0] != '\0') {
            gchar *absolute_path = philatelist_storage_absolute_path(config, stamp->image_path);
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
    philatelist_collection_free(collection);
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
      set_html_response(response, 403, g_strdup("<!DOCTYPE html><html><body><h1>Forbidden</h1><p>CSRF token invalid.</p></body></html>"));
      g_free(session_username);
      g_free(csrf_token);
      return TRUE;
    }

    if (!philatelist_session_revoke(config, csrf_token, &error)) {
      g_clear_error(&error);
      set_html_response(response, 500, g_strdup("<!DOCTYPE html><html><body><h1>Server Error</h1></body></html>"));
      g_free(session_username);
      g_free(csrf_token);
      return TRUE;
    }

    set_redirect_response(response, 303, "/admin/login");
    set_response_header(response,
                        "Set-Cookie",
                        "philatelist_session=; HttpOnly; Path=/; SameSite=Lax; Max-Age=0");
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
      set_html_response(response, 403, g_strdup("<!DOCTYPE html><html><body><h1>Forbidden</h1><p>CSRF token invalid.</p></body></html>"));
      g_free(session_username);
      g_free(csrf_token);
      return TRUE;
    }

    slug = request_form_value(request, "slug");
    title = request_form_value(request, "title");
    description = request_form_value(request, "description");

    if (slug == NULL || title == NULL ||
        !philatelist_collection_create(config,
                                       slug,
                                       title,
                                       description != NULL ? description : "",
                                       request_checkbox_enabled(request, "is_public"),
                                       NULL,
                                       &error)) {
      const gchar *message = error != NULL ? error->message : "invalid collection";
      set_html_response(response,
                        error != NULL &&
                        g_error_matches(error, PHILATELIST_COLLECTION_ERROR, PHILATELIST_COLLECTION_ERROR_ALREADY_EXISTS)
                          ? 409
                          : 400,
                        philatelist_render_admin_collection_form(message,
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
    gchar *stored_image_path = NULL;
    PhilatelistCollection *collection = NULL;
    PhilatelistHttpUpload *upload = NULL;

    if (!request_authenticated_admin(config, request, &session_username, &csrf_token)) {
      set_redirect_response(response, 303, "/admin/login");
      return TRUE;
    }

    if (!request_csrf_token_matches_session(request, csrf_token)) {
      set_html_response(response, 403, g_strdup("<!DOCTYPE html><html><body><h1>Forbidden</h1><p>CSRF token invalid.</p></body></html>"));
      g_free(session_username);
      g_free(csrf_token);
      return TRUE;
    }

    collection_slug = request_form_value(request, "collection_slug");
    title = request_form_value(request, "title");
    description = request_form_value(request, "description");
    upload = request_file_value(request, "image");

    if (collection_slug == NULL || title == NULL ||
        !philatelist_collection_get_by_slug(config, collection_slug, &collection, &error) ||
        collection == NULL ||
        upload == NULL ||
        upload->data == NULL ||
        upload->data->len == 0 ||
        !philatelist_storage_store_image(config,
                                         upload->filename,
                                         upload->data->data,
                                         upload->data->len,
                                         &stored_image_path,
                                         &error) ||
        !philatelist_stamp_create(config,
                                  collection->id,
                                  title,
                                  description != NULL ? description : "",
                                  stored_image_path != NULL ? stored_image_path : "",
                                  NULL,
                                  &error)) {
      if (stored_image_path != NULL) {
        gchar *absolute_path = philatelist_storage_absolute_path(config, stored_image_path);
        if (absolute_path != NULL) {
          g_remove(absolute_path);
          g_free(absolute_path);
        }
      }
      const gchar *message = error != NULL ? error->message : "invalid stamp";
      set_html_response(response,
                        400,
                        philatelist_render_admin_stamp_form(collection,
                                                            message,
                                                            title,
                                                            description,
                                                            NULL,
                                                            csrf_token));
      g_clear_error(&error);
      philatelist_collection_free(collection);
      g_free(session_username);
      g_free(csrf_token);
      g_free(collection_slug);
      g_free(title);
      g_free(description);
      g_free(stored_image_path);
      return TRUE;
    }

    set_redirect_response(response, 303, g_strdup_printf("/collections/%s", collection->slug));
    philatelist_collection_free(collection);
    g_free(session_username);
    g_free(csrf_token);
    g_free(collection_slug);
    g_free(title);
    g_free(description);
    g_free(stored_image_path);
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
    PhilatelistStamp *stamp = NULL;

    if (!request_authenticated_admin(config, request, &session_username, &csrf_token)) {
      g_free(id_text);
      set_redirect_response(response, 303, "/admin/login");
      return TRUE;
    }

    if (!request_csrf_token_matches_session(request, csrf_token)) {
      set_html_response(response, 403, g_strdup("<!DOCTYPE html><html><body><h1>Forbidden</h1><p>CSRF token invalid.</p></body></html>"));
      g_free(session_username);
      g_free(csrf_token);
      g_free(id_text);
      return TRUE;
    }

    category = request_form_value(request, "category");
    value = request_form_value(request, "value");

    if (!philatelist_input_parse_uint64(id_text, &stamp_id, &error) ||
        config == NULL ||
        !philatelist_stamp_get_by_id(config, (gint64) stamp_id, &stamp, &error) ||
        stamp == NULL ||
        category == NULL ||
        value == NULL ||
        !philatelist_tag_attach_to_stamp(config, (gint64) stamp_id, category, value, NULL, &error)) {
      const gchar *message = error != NULL ? error->message : "invalid tag";
      set_html_response(response,
                        400,
                        philatelist_render_admin_tag_form(stamp, message, category, value, csrf_token));
      g_clear_error(&error);
      philatelist_stamp_free(stamp);
      g_free(session_username);
      g_free(csrf_token);
      g_free(id_text);
      g_free(category);
      g_free(value);
      return TRUE;
    }

    set_redirect_response(response, 303, g_strdup_printf("/stamps/%" G_GINT64_FORMAT, (gint64) stamp_id));
    philatelist_stamp_free(stamp);
    g_free(session_username);
    g_free(csrf_token);
    g_free(id_text);
    g_free(category);
    g_free(value);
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
