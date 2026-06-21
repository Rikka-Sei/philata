#include <glib.h>
#include <glib/gstdio.h>

#include "philatelist/collection.h"
#include "philatelist/comment.h"
#include "philatelist/config.h"
#include "philatelist/render.h"
#include "philatelist/stamp.h"
#include "philatelist/tag.h"

static void
test_public_homepage_contains_expected_navigation(void)
{
  gchar *html = philatelist_render_public_homepage();

  g_assert_nonnull(g_strstr_len(html, -1, "<!DOCTYPE html>"));
  g_assert_nonnull(g_strstr_len(html, -1, "/collections"));
  g_assert_nonnull(g_strstr_len(html, -1, "Philatelist"));

  g_free(html);
}

static void
test_admin_login_contains_post_form(void)
{
  gchar *html = philatelist_render_admin_login();

  g_assert_nonnull(g_strstr_len(html, -1, "action=\"/admin/login\""));
  g_assert_nonnull(g_strstr_len(html, -1, "method=\"post\""));
  g_assert_nonnull(g_strstr_len(html, -1, "name=\"username\""));
  g_assert_nonnull(g_strstr_len(html, -1, "name=\"password\""));

  g_free(html);
}

static void
test_renderer_supports_external_override_templates(void)
{
  PhilatelistConfig config = { 0 };
  gchar *root_dir = g_dir_make_tmp("philatelist-render-override-XXXXXX", NULL);
  gchar *template_dir = NULL;
  gchar *template_path = NULL;
  gchar *html = NULL;
  GError *error = NULL;

  g_assert_nonnull(root_dir);
  template_dir = g_build_filename(root_dir, "public", NULL);
  g_assert_cmpint(g_mkdir_with_parents(template_dir, 0700), ==, 0);
  template_path = g_build_filename(template_dir, "home.html.tpl", NULL);
  g_assert_true(g_file_set_contents(template_path,
                                    "<!DOCTYPE html><html><body>Override Home</body></html>",
                                    -1,
                                    NULL));

  config.template_user_override_dir = g_strdup(root_dir);
  config.template_system_dirs = g_ptr_array_new_with_free_func(g_free);
  config.template_compiled_cache_enabled = TRUE;
  config.template_render_cache_enabled = TRUE;
  config.template_render_cache_entries = 64;
  config.template_render_cache_ttl_sec = 60;

  g_assert_true(philatelist_render_configure(&config, &error));
  g_assert_no_error(error);

  html = philatelist_render_public_homepage();
  g_assert_nonnull(g_strstr_len(html, -1, "Override Home"));

  g_free(html);
  philatelist_render_shutdown();
  g_assert_cmpint(g_remove(template_path), ==, 0);
  g_assert_cmpint(g_rmdir(template_dir), ==, 0);
  g_assert_cmpint(g_rmdir(root_dir), ==, 0);
  g_ptr_array_unref(config.template_system_dirs);
  g_free(config.template_user_override_dir);
  g_free(template_path);
  g_free(template_dir);
  g_free(root_dir);
}

static void
test_stamp_detail_renders_media_image(void)
{
  PhilatelistCollection collection = {
    .id = 1,
    .slug = (gchar *) "china-1897",
    .title = (gchar *) "China 1897",
    .description = (gchar *) "",
    .is_public = TRUE
  };
  PhilatelistStamp stamp = {
    .id = 7,
    .collection_id = 1,
    .title = (gchar *) "Red Revenue",
    .description = (gchar *) "Classic overprint",
    .image_path = (gchar *) "images/2024/01/test.jpg"
  };
  gchar *html = philatelist_render_stamp_detail(&collection, &stamp, NULL);

  g_assert_nonnull(g_strstr_len(html, -1, "src=\"/media/images/2024/01/test.jpg\""));
  g_assert_nonnull(g_strstr_len(html, -1, "loading=\"lazy\""));

  g_free(html);
}

static void
test_stamp_detail_renders_comments_and_form(void)
{
  PhilatelistCollection collection = {
    .id = 1,
    .slug = (gchar *) "china-1897",
    .title = (gchar *) "China 1897",
    .description = (gchar *) "",
    .is_public = TRUE
  };
  PhilatelistStamp stamp = {
    .id = 7,
    .collection_id = 1,
    .title = (gchar *) "Red Revenue",
    .description = (gchar *) "",
    .image_path = (gchar *) ""
  };
  PhilatelistComment comment = {
    .id = 3,
    .stamp_id = 7,
    .author_name = (gchar *) "Dave",
    .author_email = (gchar *) "",
    .body = (gchar *) "Wonderful overprint!",
    .status = (gchar *) "approved",
    .created_at = (gchar *) "2024-01-01"
  };
  GPtrArray *comments = g_ptr_array_new();
  gchar *html = NULL;

  g_ptr_array_add(comments, &comment);
  html = philatelist_render_stamp_detail(&collection, &stamp, comments);

  g_assert_nonnull(g_strstr_len(html, -1, "Dave"));
  g_assert_nonnull(g_strstr_len(html, -1, "Wonderful overprint!"));
  g_assert_nonnull(g_strstr_len(html, -1, "action=\"/stamps/7/comments\""));
  g_assert_nonnull(g_strstr_len(html, -1, "name=\"author_name\""));
  g_assert_nonnull(g_strstr_len(html, -1, "name=\"website\""));

  g_free(html);
  g_ptr_array_unref(comments);
}

static void
test_admin_share_form_has_validity_input(void)
{
  PhilatelistCollection collection = {
    .id = 1,
    .slug = (gchar *) "album",
    .title = (gchar *) "Album",
    .description = (gchar *) "",
    .is_public = FALSE
  };
  gchar *html = philatelist_render_admin_share_form(&collection, NULL, "csrf-token");

  g_assert_nonnull(g_strstr_len(html, -1, "name=\"valid_days\""));

  g_free(html);
}

static void
test_admin_stamp_exif_form_prefills_values_and_targets_exif_endpoint(void)
{
  PhilatelistStamp stamp = {
    .id = 42,
    .collection_id = 1,
    .title = (gchar *) "Red Revenue",
    .description = (gchar *) "",
    .image_path = (gchar *) "",
    .exif_taken_at = (gchar *) "2024:06:01 10:30:00",
    .exif_camera_make = (gchar *) "Canon",
    .exif_camera_model = (gchar *) "EOS R5",
    .exif_gps_latitude = (gchar *) "31/1, 14/1, 0/1",
    .exif_gps_longitude = (gchar *) "121/1, 28/1, 0/1"
  };
  gchar *html = philatelist_render_admin_stamp_exif_form(&stamp, "csrf-token-xyz");

  /* 表单提交到 POST /admin/stamps/<id>/exif，含 CSRF 隐藏字段。 */
  g_assert_nonnull(g_strstr_len(html, -1, "action=\"/admin/stamps/42/exif\""));
  g_assert_nonnull(g_strstr_len(html, -1, "method=\"post\""));
  g_assert_nonnull(g_strstr_len(html, -1, "name=\"csrf_token\""));
  g_assert_nonnull(g_strstr_len(html, -1, "csrf-token-xyz"));
  /* 预填当前 EXIF 值（含仅管理员可见的 GPS）。 */
  g_assert_nonnull(g_strstr_len(html, -1, "2024:06:01 10:30:00"));
  g_assert_nonnull(g_strstr_len(html, -1, "Canon"));
  g_assert_nonnull(g_strstr_len(html, -1, "EOS R5"));
  g_assert_nonnull(g_strstr_len(html, -1, "31/1, 14/1, 0/1"));
  g_assert_nonnull(g_strstr_len(html, -1, "121/1, 28/1, 0/1"));
  /* 字段 name 与 POST handler（http.c /admin/stamps/<id>/exif）读取的键一致。 */
  g_assert_nonnull(g_strstr_len(html, -1, "name=\"exif_taken_at\""));
  g_assert_nonnull(g_strstr_len(html, -1, "name=\"exif_camera_make\""));
  g_assert_nonnull(g_strstr_len(html, -1, "name=\"exif_camera_model\""));
  g_assert_nonnull(g_strstr_len(html, -1, "name=\"exif_gps_latitude\""));
  g_assert_nonnull(g_strstr_len(html, -1, "name=\"exif_gps_longitude\""));
  /* GPS 字段标注"仅管理员可见"。 */
  g_assert_nonnull(g_strstr_len(html, -1, "仅管理员可见"));

  g_free(html);
}

static void
test_homepage_contains_search_form(void)
{
  gchar *html = philatelist_render_public_homepage();

  g_assert_nonnull(g_strstr_len(html, -1, "action=\"/search\""));
  g_assert_nonnull(g_strstr_len(html, -1, "name=\"q\""));

  g_free(html);
}

static void
test_homepage_renders_tag_cloud(void)
{
  PhilatelistTag region_tag = {
    .id = 1,
    .category = (gchar *) "region",
    .value = (gchar *) "china"
  };
  GPtrArray *tags = g_ptr_array_new();
  gchar *html = NULL;

  g_ptr_array_add(tags, &region_tag);
  html = philatelist_render_public_homepage_with_collections(NULL, tags);

  g_assert_nonnull(g_strstr_len(html, -1, "/tags/region/china"));

  g_free(html);
  g_ptr_array_unref(tags);
}

static void
test_stamp_detail_shows_exif_but_hides_gps(void)
{
  PhilatelistCollection collection = {
    .id = 1,
    .slug = (gchar *) "china-1897",
    .title = (gchar *) "China 1897",
    .description = (gchar *) "",
    .is_public = TRUE
  };
  PhilatelistStamp stamp = {
    .id = 7,
    .collection_id = 1,
    .title = (gchar *) "Red Revenue",
    .description = (gchar *) "",
    .image_path = (gchar *) "",
    .exif_taken_at = (gchar *) "2024:06:01 10:30:00",
    .exif_camera_make = (gchar *) "Canon",
    .exif_camera_model = (gchar *) "EOS R5",
    .exif_gps_latitude = (gchar *) "31/1, 14/1, 0/1",
    .exif_gps_longitude = (gchar *) "121/1, 28/1, 0/1"
  };
  gchar *html = philatelist_render_stamp_detail(&collection, &stamp, NULL);

  /* 拍摄时间与相机信息对公众可见。 */
  g_assert_nonnull(g_strstr_len(html, -1, "Canon"));
  g_assert_nonnull(g_strstr_len(html, -1, "EOS R5"));
  g_assert_nonnull(g_strstr_len(html, -1, "2024:06:01 10:30:00"));
  /* GPS 默认不对公众展示（§4.5）。 */
  g_assert_null(g_strstr_len(html, -1, "31/1"));
  g_assert_null(g_strstr_len(html, -1, "121/1"));

  g_free(html);
}

static void
test_stamp_detail_localizes_ui_strings(void)
{
  gchar *dir = g_dir_make_tmp("philatelist-render-i18n-XXXXXX", NULL);
  gchar *zh = g_build_filename(dir, "zh.ini", NULL);
  gchar *en = g_build_filename(dir, "en.ini", NULL);
  PhilatelistI18n *i18n = NULL;
  PhilatelistCollection collection = {
    .id = 1, .slug = (gchar *) "china-1897", .title = (gchar *) "China 1897",
    .description = (gchar *) "", .is_public = TRUE
  };
  PhilatelistStamp stamp = {
    .id = 7, .collection_id = 1, .title = (gchar *) "Red Revenue",
    .description = (gchar *) "", .image_path = (gchar *) ""
  };
  gchar *html_en = NULL;
  gchar *html_zh = NULL;

  g_file_set_contents(zh, "[messages]\nnav.back_to_collection=返回收藏\ncomment.section=评论\n", -1, NULL);
  g_file_set_contents(en, "[messages]\nnav.back_to_collection=Back to collection\ncomment.section=Comments\n", -1, NULL);

  i18n = philatelist_i18n_new(dir, "zh", NULL);
  g_assert_nonnull(i18n);
  philatelist_render_set_i18n(i18n);

  philatelist_render_set_request_locale("en");
  html_en = philatelist_render_stamp_detail(&collection, &stamp, NULL);
  g_assert_nonnull(g_strstr_len(html_en, -1, "Back to collection"));
  g_assert_nonnull(g_strstr_len(html_en, -1, "Comments"));

  philatelist_render_set_request_locale("zh");
  html_zh = philatelist_render_stamp_detail(&collection, &stamp, NULL);
  g_assert_nonnull(g_strstr_len(html_zh, -1, "返回收藏"));
  g_assert_nonnull(g_strstr_len(html_zh, -1, "评论"));

  /* 复位全局注入，避免影响后续用例。 */
  philatelist_render_set_i18n(NULL);
  philatelist_render_set_request_locale(NULL);

  g_free(html_en);
  g_free(html_zh);
  philatelist_i18n_free(i18n);
  g_remove(zh);
  g_remove(en);
  g_rmdir(dir);
  g_free(zh);
  g_free(en);
  g_free(dir);
}

static void
test_stamp_detail_escapes_html_in_fields(void)
{
  PhilatelistCollection collection = {
    .id = 1, .slug = (gchar *) "a", .title = (gchar *) "A",
    .description = (gchar *) "", .is_public = TRUE
  };
  PhilatelistStamp stamp = {
    .id = 1, .collection_id = 1,
    .title = (gchar *) "<script>alert('xss')</script>",
    .description = (gchar *) "", .image_path = (gchar *) ""
  };
  gchar *html = philatelist_render_stamp_detail(&collection, &stamp, NULL);

  /* 用户可控字段（标题）中的脚本必须被 HTML 转义，绝不能原样进入页面（XSS）。 */
  g_assert_null(g_strstr_len(html, -1, "<script>alert"));
  g_assert_nonnull(g_strstr_len(html, -1, "&lt;script&gt;"));

  g_free(html);
}

static void
test_homepage_localizes_nav(void)
{
  gchar *dir = g_dir_make_tmp("philatelist-nav-i18n-XXXXXX", NULL);
  gchar *zh = g_build_filename(dir, "zh.ini", NULL);
  gchar *en = g_build_filename(dir, "en.ini", NULL);
  PhilatelistI18n *i18n = NULL;
  gchar *html = NULL;

  g_file_set_contents(zh, "[messages]\nnav.home=首页\nnav.collections=收藏\nnav.admin_login=管理登录\n", -1, NULL);
  g_file_set_contents(en, "[messages]\nnav.home=Home\nnav.collections=Collections\nnav.admin_login=Admin Login\n", -1, NULL);

  i18n = philatelist_i18n_new(dir, "zh", NULL);
  g_assert_nonnull(i18n);
  philatelist_render_set_i18n(i18n);

  philatelist_render_set_request_locale("en");
  html = philatelist_render_public_homepage();
  g_assert_nonnull(g_strstr_len(html, -1, ">Home<"));
  g_assert_nonnull(g_strstr_len(html, -1, ">Collections<"));

  philatelist_render_set_i18n(NULL);
  philatelist_render_set_request_locale(NULL);

  g_free(html);
  philatelist_i18n_free(i18n);
  g_remove(zh);
  g_remove(en);
  g_rmdir(dir);
  g_free(zh);
  g_free(en);
  g_free(dir);
}

int
main(int argc, char **argv)
{
  g_test_init(&argc, &argv, NULL);

  g_test_add_func("/render/public-homepage/contains-expected-navigation",
                  test_public_homepage_contains_expected_navigation);
  g_test_add_func("/render/public-homepage/contains-search-form",
                  test_homepage_contains_search_form);
  g_test_add_func("/render/public-homepage/renders-tag-cloud",
                  test_homepage_renders_tag_cloud);
  g_test_add_func("/render/admin-login/contains-post-form",
                  test_admin_login_contains_post_form);
  g_test_add_func("/render/public-homepage/supports-external-override-templates",
                  test_renderer_supports_external_override_templates);
  g_test_add_func("/render/stamp-detail/renders-media-image",
                  test_stamp_detail_renders_media_image);
  g_test_add_func("/render/stamp-detail/renders-comments-and-form",
                  test_stamp_detail_renders_comments_and_form);
  g_test_add_func("/render/stamp-detail/shows-exif-hides-gps",
                  test_stamp_detail_shows_exif_but_hides_gps);
  g_test_add_func("/render/stamp-detail/localizes-ui-strings",
                  test_stamp_detail_localizes_ui_strings);
  g_test_add_func("/render/stamp-detail/escapes-html-in-fields",
                  test_stamp_detail_escapes_html_in_fields);
  g_test_add_func("/render/public-homepage/localizes-nav",
                  test_homepage_localizes_nav);
  g_test_add_func("/render/admin-share-form/has-validity-input",
                  test_admin_share_form_has_validity_input);
  g_test_add_func("/render/admin-stamp-exif-form/prefills-values-and-targets-exif-endpoint",
                  test_admin_stamp_exif_form_prefills_values_and_targets_exif_endpoint);

  return g_test_run();
}
