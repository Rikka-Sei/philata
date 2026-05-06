#include "http_internal.h"

#include "log.h"
#include "philatelist/collection.h"
#include "philatelist/input.h"
#include "philatelist/render.h"
#include "philatelist/search.h"
#include "philatelist/share.h"
#include "philatelist/stamp.h"
#include "philatelist/tag.h"

#include <string.h>

void
philatelist_handler_homepage(const PhilatelistConfig *config,
                              PhilatelistHttpResponse *response)
{
  GError *error = NULL;
  GPtrArray *collections = config != NULL
    ? philatelist_collection_list_public(config, &error) : NULL;
  set_html_response(response, 200,
    collections ? philatelist_render_public_homepage_with_collections(collections)
                : philatelist_render_public_homepage());
  if (collections) g_ptr_array_unref(collections); else g_clear_error(&error);
}

void
philatelist_handler_collections(const PhilatelistConfig *config,
                                 PhilatelistHttpResponse *response)
{
  GError *error = NULL;
  GPtrArray *collections = config != NULL
    ? philatelist_collection_list_public(config, &error) : NULL;
  set_html_response(response, 200,
    collections ? philatelist_render_collection_listing_with_items(collections)
                : philatelist_render_collection_listing());
  if (collections) g_ptr_array_unref(collections); else g_clear_error(&error);
}

void
philatelist_handler_search(const PhilatelistConfig *config,
                            const PhilatelistHttpRequest *request,
                            PhilatelistHttpResponse *response)
{
  const gchar *query = request_query_value(request, "q");
  PhilatelistSearchResults *results = NULL;
  GError *error = NULL;
  if (config && query && philatelist_search_public(config, query, &results, &error) && results) {
    set_html_response(response, 200, philatelist_render_search_results(results));
    philatelist_search_results_free(results);
  } else if (!query || !query[0]) {
    set_html_response(response, 200,
      g_strdup("<!DOCTYPE html><html><body><h1>Search</h1><p>请输入查询词。</p></body></html>"));
  } else {
    g_clear_error(&error);
    set_html_response(response, 400,
      g_strdup("<!DOCTYPE html><html><body><h1>Search</h1><p>查询无效。</p></body></html>"));
  }
}

void
philatelist_handler_tags(const PhilatelistConfig *config,
                          PhilatelistHttpResponse *response)
{
  GError *error = NULL;
  GPtrArray *tags = config ? philatelist_tag_list_all(config, &error) : NULL;
  set_html_response(response, 200,
    tags ? philatelist_render_tag_listing(tags)
         : g_strdup("<!DOCTYPE html><html><body><h1>Tags</h1></body></html>"));
  if (tags) g_ptr_array_unref(tags); else g_clear_error(&error);
}

void
philatelist_handler_tag_detail(const PhilatelistConfig *config,
                                const PhilatelistHttpRequest *request,
                                PhilatelistHttpResponse *response)
{
  const gchar *rest = request->path + strlen("/tags/");
  const gchar *slash = strchr(rest, '/');
  GError *error = NULL;
  if (!slash || slash == rest || !slash[1]) {
    set_html_response(response, 404,
      g_strdup("<!DOCTYPE html><html><body><h1>Not Found</h1></body></html>"));
    return;
  }
  gchar *category = g_strndup(rest, slash - rest);
  PhilatelistTag *tag = NULL;
  GPtrArray *stamps = NULL;
  if (config && philatelist_tag_find(config, category, slash + 1, &tag, &error) && tag) {
    stamps = philatelist_tag_list_public_stamps(config, tag->category, tag->value, &error);
    set_html_response(response, 200, philatelist_render_tag_detail(tag, stamps));
    if (stamps) g_ptr_array_unref(stamps); else g_clear_error(&error);
    philatelist_tag_free(tag);
  } else {
    g_clear_error(&error);
    set_html_response(response, 404,
      g_strdup("<!DOCTYPE html><html><body><h1>Not Found</h1></body></html>"));
  }
  g_free(category);
}

void
philatelist_handler_collection_detail(const PhilatelistConfig *config,
                                       const PhilatelistHttpRequest *request,
                                       PhilatelistHttpResponse *response)
{
  const gchar *slug = request->path + strlen("/collections/");
  PhilatelistCollection *collection = NULL;
  GPtrArray *stamps = NULL;
  GError *error = NULL;
  if (config && philatelist_collection_get_public_by_slug(config, slug, &collection, &error) && collection) {
    stamps = philatelist_stamp_list_for_collection(config, collection->id, &error);
    set_html_response(response, 200, philatelist_render_collection_detail_with_stamps(collection, stamps));
    if (stamps) g_ptr_array_unref(stamps); else g_clear_error(&error);
    philatelist_collection_free(collection);
  } else {
    g_clear_error(&error);
    set_html_response(response, 404,
      g_strdup("<!DOCTYPE html><html><body><h1>Not Found</h1></body></html>"));
  }
}

void
philatelist_handler_stamp_detail(const PhilatelistConfig *config,
                                  const PhilatelistHttpRequest *request,
                                  PhilatelistHttpResponse *response)
{
  const gchar *id_text = request->path + strlen("/stamps/");
  guint64 stamp_id = 0;
  PhilatelistStamp *stamp = NULL;
  PhilatelistCollection *collection = NULL;
  GError *error = NULL;
  if (!philatelist_input_parse_uint64(id_text, &stamp_id, &error) || !config ||
      !philatelist_stamp_get_public_by_id(config, (gint64)stamp_id, &stamp, &error) || !stamp) {
    g_clear_error(&error); philatelist_stamp_free(stamp);
    set_html_response(response, 404,
      g_strdup("<!DOCTYPE html><html><body><h1>Not Found</h1></body></html>"));
    return;
  }
  if (!philatelist_collection_get_by_id(config, stamp->collection_id, &collection, &error))
    g_clear_error(&error);
  set_html_response(response, 200, philatelist_render_stamp_detail(collection, stamp));
  philatelist_collection_free(collection);
  philatelist_stamp_free(stamp);
}

void
philatelist_handler_share_view(const PhilatelistConfig *config,
                                const PhilatelistHttpRequest *request,
                                PhilatelistHttpResponse *response)
{
  const gchar *share_token = request->path + strlen("/share/");
  gint64 collection_id = 0;
  GError *error = NULL;
  if (config && share_token[0] &&
      philatelist_share_lookup_collection_id(config, share_token, &collection_id, &error) &&
      collection_id != 0) {
    set_html_response(response, 200, philatelist_render_share_password_form(request->path, NULL));
  } else {
    g_clear_error(&error);
    set_html_response(response, 404,
      g_strdup("<!DOCTYPE html><html><body><h1>Not Found</h1></body></html>"));
  }
}
