#include "http_internal.h"

#include "log.h"
#include "philatelist/collection.h"
#include "philatelist/comment.h"
#include "philatelist/input.h"
#include "philatelist/rate_limit.h"
#include "philatelist/render.h"
#include "philatelist/search.h"
#include "philatelist/share.h"
#include "philatelist/stamp.h"
#include "philatelist/storage.h"
#include "philatelist/tag.h"

#include <string.h>

void
philatelist_handler_homepage(const PhilatelistConfig *config,
                              PhilatelistHttpResponse *response)
{
  GError *error = NULL;
  GError *tag_error = NULL;
  GPtrArray *collections = config != NULL
    ? philatelist_collection_list_public(config, &error) : NULL;
  GPtrArray *tags = config != NULL
    ? philatelist_tag_list_all(config, &tag_error) : NULL;
  set_html_response(response, 200,
    collections ? philatelist_render_public_homepage_with_collections(collections, tags)
                : philatelist_render_public_homepage());
  if (collections) g_ptr_array_unref(collections); else g_clear_error(&error);
  if (tags) g_ptr_array_unref(tags); else g_clear_error(&tag_error);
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
  const gchar *page_str = request_query_value(request, "page");
  guint page = 1;
  PhilatelistSearchResults *results = NULL;
  GError *error = NULL;
  if (page_str != NULL && page_str[0] != '\0') {
    gchar *end = NULL;
    gulong parsed = strtoul(page_str, &end, 10);
    if (end != page_str && parsed > 0) page = (guint) parsed;
  }
  if (config && query && philatelist_search_public(config, query, page, 0, &results, &error) && results) {
    set_html_response(response, 200, philatelist_render_search_results(results));
    philatelist_search_results_free(results);
  } else if (!query || !query[0]) {
    set_html_response(response, 200,
      philatelist_render_error_page(200, "搜索", "请输入查询词"));
  } else {
    g_clear_error(&error);
    set_html_response(response, 400,
      philatelist_render_error_page(400, "查询无效", "查询无效"));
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
         : philatelist_render_error_page(200, "标签", ""));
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
      philatelist_render_error_page(404, "未找到", "页面不存在"));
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
      philatelist_render_error_page(404, "未找到", "页面不存在"));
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
      philatelist_render_error_page(404, "未找到", "页面不存在"));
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
      philatelist_render_error_page(404, "未找到", "页面不存在"));
    return;
  }
  if (!philatelist_collection_get_by_id(config, stamp->collection_id, &collection, &error))
    g_clear_error(&error);
  {
    GError *comment_error = NULL;
    GPtrArray *comments = philatelist_comment_list_approved(config, (gint64) stamp_id, &comment_error);
    set_html_response(response, 200, philatelist_render_stamp_detail(collection, stamp, comments));
    if (comments != NULL) {
      g_ptr_array_unref(comments);
    } else {
      g_clear_error(&comment_error);
    }
  }
  philatelist_collection_free(collection);
  philatelist_stamp_free(stamp);
}

static const gchar *
media_content_type_for_path(const gchar *path)
{
  if (g_str_has_suffix(path, ".png")) {
    return "image/png";
  }
  if (g_str_has_suffix(path, ".jpg") || g_str_has_suffix(path, ".jpeg")) {
    return "image/jpeg";
  }
  if (g_str_has_suffix(path, ".webp")) {
    return "image/webp";
  }
  return "application/octet-stream";
}

void
philatelist_handler_media(const PhilatelistConfig *config,
                          const PhilatelistHttpRequest *request,
                          PhilatelistHttpResponse *response)
{
  const gchar *relpath = request->path + strlen("/media/");
  gboolean found = FALSE;
  gboolean is_public = FALSE;
  guint8 *data = NULL;
  gsize data_len = 0;
  gchar *session_username = NULL;
  GError *error = NULL;

  /* Resolve the owning collection's visibility. Unknown paths 404 so a media
   * URL never reveals whether private content exists. */
  if (config == NULL || relpath[0] == '\0' ||
      !philatelist_stamp_image_visibility(config, relpath, &found, &is_public, NULL, &error) ||
      !found) {
    g_clear_error(&error);
    set_html_response(response, 404,
      philatelist_render_error_page(404, "未找到", "页面不存在"));
    return;
  }
  g_clear_error(&error);

  /* Public images are served to anyone; private images only to an authenticated
   * admin. (Share-authorized viewing of private images is a planned refinement.) */
  if (!is_public && !request_session_username(config, request, &session_username)) {
    set_html_response(response, 404,
      philatelist_render_error_page(404, "未找到", "页面不存在"));
    return;
  }
  g_free(session_username);

  if (!philatelist_storage_read_image(config, relpath, &data, &data_len, &error)) {
    g_clear_error(&error);
    set_html_response(response, 404,
      philatelist_render_error_page(404, "未找到", "页面不存在"));
    return;
  }

  /* 内容派生 ETag：客户端据此做条件请求，图像未变更则免重传（§7）。 */
  {
    gchar *digest = g_compute_checksum_for_data(G_CHECKSUM_SHA256, data, data_len);
    gchar *etag = g_strdup_printf("\"%s\"", digest);

    if (request->if_none_match != NULL && g_strcmp0(request->if_none_match, etag) == 0) {
      /* 客户端缓存仍然有效：回 304 Not Modified，不重传图像主体。 */
      g_free(data);
      set_binary_response(response, 304, media_content_type_for_path(relpath), NULL, 0);
    } else {
      set_binary_response(response, 200, media_content_type_for_path(relpath), data, data_len);
    }

    set_response_header(response, "ETag", etag);
    set_response_header(response, "Cache-Control",
                        is_public ? "public, max-age=86400" : "private, no-store");
    g_free(digest);
    g_free(etag);
  }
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
      philatelist_render_error_page(404, "未找到", "页面不存在"));
  }
}

/* 评论提交的进程级速率限制（§4.8 反垃圾）：按客户端 IP 在窗口内计量提交次数。
 * 阈值取自配置 limits.comment_rate_capacity / comment_rate_window_sec（默认 5 条 / 60 秒），
 * 首次创建即固化（config 在进程内为常量）。懒初始化，整个进程共享一份限流器。 */
static PhilatelistRateLimiter *
comment_rate_limiter(const PhilatelistConfig *config)
{
  static gsize once = 0;
  static PhilatelistRateLimiter *limiter = NULL;

  if (g_once_init_enter(&once)) {
    guint capacity = (config != NULL && config->limits.comment_rate_capacity > 0)
                       ? config->limits.comment_rate_capacity
                       : PHILATELIST_DEFAULT_COMMENT_RATE_CAPACITY;
    guint window_sec = (config != NULL && config->limits.comment_rate_window_sec > 0)
                         ? config->limits.comment_rate_window_sec
                         : PHILATELIST_DEFAULT_COMMENT_RATE_WINDOW_SEC;

    limiter = philatelist_rate_limiter_new(capacity,
                                           (gint64) window_sec * G_GINT64_CONSTANT(1000000));
    g_once_init_leave(&once, 1);
  }
  return limiter;
}

void
philatelist_handler_stamp_comment_post(const PhilatelistConfig *config,
                                       const PhilatelistHttpRequest *request,
                                       PhilatelistHttpResponse *response,
                                       const gchar *id_text)
{
  guint64 stamp_id = 0;
  gchar *honeypot = request_form_value(request, "website");
  gboolean is_bot = (honeypot != NULL && honeypot[0] != '\0');
  gchar *author_name = NULL;
  gchar *author_email = NULL;
  gchar *body = NULL;
  gint64 comment_id = 0;
  gchar *redirect_path = NULL;
  GError *error = NULL;

  g_free(honeypot);

  if (id_text == NULL || !philatelist_input_parse_uint64(id_text, &stamp_id, &error)) {
    g_clear_error(&error);
    set_html_response(response, 404,
      philatelist_render_error_page(404, "未找到", "页面不存在"));
    return;
  }
  redirect_path = g_strdup_printf("/stamps/%" G_GUINT64_FORMAT, stamp_id);

  /* Honeypot: the form carries a hidden "website" field that humans never see
   * and therefore leave empty; bots fill every field. A filled honeypot is
   * silently accepted (303, no error) but persists nothing. */
  if (is_bot) {
    set_redirect_response(response, 303, redirect_path);
    g_free(redirect_path);
    return;
  }

  /* IP 速率限制（§4.8 反垃圾的第二道防线）：超出阈值返回 429，挡住脚本灌水。 */
  if (!philatelist_rate_limiter_allow(comment_rate_limiter(config),
                                      request->client_ip != NULL ? request->client_ip : "unknown",
                                      g_get_monotonic_time())) {
    g_free(redirect_path);
    set_html_response(response, 429,
      philatelist_render_error_page(429, "请求过于频繁", "评论提交过于频繁，请稍后再试"));
    return;
  }

  author_name = request_form_value(request, "author_name");
  author_email = request_form_value(request, "author_email");
  body = request_form_value(request, "body");

  if (philatelist_comment_create(config, (gint64) stamp_id,
                                 author_name != NULL ? author_name : "",
                                 author_email != NULL ? author_email : "",
                                 body != NULL ? body : "",
                                 "",
                                 &comment_id,
                                 &error)) {
    set_redirect_response(response, 303, redirect_path);
  } else {
    g_clear_error(&error);
    set_html_response(response, 400,
      philatelist_render_error_page(400, "评论无效", "请填写昵称和评论内容"));
  }

  g_free(redirect_path);
  g_free(author_name);
  g_free(author_email);
  g_free(body);
}
