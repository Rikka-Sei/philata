#include <glib.h>
#include <glib/gstdio.h>

#include "philatelist/collection.h"
#include "philatelist/migrate.h"
#include "philatelist/gemini_server.h"
#include "philatelist/stamp.h"
#include "philatelist/tag.h"

static void
init_sqlite_config(PhilatelistConfig *config,
                   const gchar *db_path,
                   const gchar *migration_dir)
{
  memset(config, 0, sizeof(*config));
  config->db_backend = PHILATELIST_DB_BACKEND_SQLITE;
  config->sqlite_path = g_strdup(db_path);
  config->migration_dir = g_strdup(migration_dir);
  config->template_system_dirs = g_ptr_array_new_with_free_func(g_free);
  config->template_compiled_cache_enabled = TRUE;
  config->template_render_cache_enabled = TRUE;
  config->template_render_cache_entries = 16;
  config->template_render_cache_ttl_sec = 60;
}

static void
clear_inline_config(PhilatelistConfig *config)
{
  g_free(config->sqlite_path);
  g_free(config->migration_dir);
  if (config->template_system_dirs != NULL) {
    g_ptr_array_unref(config->template_system_dirs);
  }
}

static gchar *
project_migrations_dir(void)
{
  gchar *cwd = g_get_current_dir();
  gchar *dir = g_canonicalize_filename("../migrations", cwd);
  g_free(cwd);
  return dir;
}

static void
test_parses_absolute_gemini_uri_into_path(void)
{
  gchar *path = NULL;
  GError *error = NULL;

  g_assert_true(philatelist_gemini_parse_request("gemini://example.org/collections\r\n", &path, &error));
  g_assert_no_error(error);
  g_assert_cmpstr(path, ==, "/collections");

  g_free(path);
}

static void
test_rejects_non_gemini_scheme(void)
{
  gchar *path = NULL;
  GError *error = NULL;

  g_assert_false(philatelist_gemini_parse_request("https://example.org/\r\n", &path, &error));
  g_assert_error(error, PHILATELIST_GEMINI_ERROR, PHILATELIST_GEMINI_ERROR_INVALID_SCHEME);
  g_assert_null(path);

  g_clear_error(&error);
}

static void
test_dispatches_public_homepage(void)
{
  PhilatelistGeminiResponse response = { 0 };

  g_assert_true(philatelist_gemini_dispatch_path(NULL, "/", &response));
  g_assert_cmpuint(response.status_code, ==, 20);
  g_assert_cmpstr(response.meta, ==, "text/gemini; charset=utf-8");
  g_assert_nonnull(g_strstr_len(response.body, -1, "# Philatelist"));

  philatelist_gemini_response_clear(&response);
}

static void
test_dispatches_unknown_path_as_not_found(void)
{
  PhilatelistGeminiResponse response = { 0 };

  g_assert_true(philatelist_gemini_dispatch_path(NULL, "/admin", &response));
  g_assert_cmpuint(response.status_code, ==, 51);
  g_assert_cmpstr(response.meta, ==, "Not Found");

  philatelist_gemini_response_clear(&response);
}

static void
test_dispatches_real_collection_from_database(void)
{
  gchar *db_path = g_build_filename(g_get_tmp_dir(), "philatelist-gemini-collection.db", NULL);
  gchar *migration_dir = project_migrations_dir();
  PhilatelistConfig config;
  PhilatelistGeminiResponse response = { 0 };
  PhilatelistGeminiResponse stamp_response = { 0 };
  PhilatelistGeminiResponse tag_response = { 0 };
  gint64 collection_id = 0;
  gint64 stamp_id = 0;
  gchar *stamp_path = NULL;
  GError *error = NULL;

  g_remove(db_path);
  init_sqlite_config(&config, db_path, migration_dir);
  g_assert_true(philatelist_migrate_apply_pending(&config, NULL, &error));
  g_assert_no_error(error);
  g_assert_true(philatelist_collection_create(&config,
                                              "china-1897",
                                              "China 1897",
                                              "First public collection",
                                              TRUE,
                                              &collection_id,
                                              &error));
  g_assert_no_error(error);
  g_assert_true(philatelist_stamp_create(&config,
                                         collection_id,
                                         "Red Revenue",
                                         "Classic overprint issue",
                                         "/images/red-revenue.jpg",
                                         &stamp_id,
                                         &error));
  g_assert_no_error(error);
  g_assert_true(philatelist_tag_attach_to_stamp(&config, stamp_id, "region", "china", NULL, &error));
  g_assert_no_error(error);

  g_assert_true(philatelist_gemini_dispatch_path(&config, "/collections/china-1897", &response));
  g_assert_cmpuint(response.status_code, ==, 20);
  g_assert_nonnull(g_strstr_len(response.body, -1, "China 1897"));
  g_assert_nonnull(g_strstr_len(response.body, -1, "First public collection"));
  g_assert_nonnull(g_strstr_len(response.body, -1, "Red Revenue"));

  stamp_path = g_strdup_printf("/stamps/%" G_GINT64_FORMAT, stamp_id);
  g_assert_true(philatelist_gemini_dispatch_path(&config, stamp_path, &stamp_response));
  g_assert_cmpuint(stamp_response.status_code, ==, 20);
  g_assert_nonnull(g_strstr_len(stamp_response.body, -1, "Classic overprint issue"));
  g_assert_true(philatelist_gemini_dispatch_path(&config, "/tags/region/china", &tag_response));
  g_assert_cmpuint(tag_response.status_code, ==, 20);
  g_assert_nonnull(g_strstr_len(tag_response.body, -1, "Red Revenue"));

  philatelist_gemini_response_clear(&response);
  philatelist_gemini_response_clear(&stamp_response);
  philatelist_gemini_response_clear(&tag_response);
  g_free(stamp_path);
  clear_inline_config(&config);
  g_assert_cmpint(g_remove(db_path), ==, 0);
  g_free(db_path);
  g_free(migration_dir);
}

static void
test_dispatches_search_results_from_database(void)
{
  gchar *db_path = g_build_filename(g_get_tmp_dir(), "philatelist-gemini-search.db", NULL);
  gchar *migration_dir = project_migrations_dir();
  PhilatelistConfig config;
  PhilatelistGeminiResponse response = { 0 };
  gint64 collection_id = 0;
  gint64 stamp_id = 0;
  GError *error = NULL;

  g_remove(db_path);
  init_sqlite_config(&config, db_path, migration_dir);
  g_assert_true(philatelist_migrate_apply_pending(&config, NULL, &error));
  g_assert_no_error(error);
  g_assert_true(philatelist_collection_create(&config,
                                              "china-1897",
                                              "China 1897",
                                              "Public collection",
                                              TRUE,
                                              &collection_id,
                                              &error));
  g_assert_no_error(error);
  g_assert_true(philatelist_stamp_create(&config,
                                         collection_id,
                                         "Red Revenue",
                                         "Classic overprint issue",
                                         "",
                                         &stamp_id,
                                         &error));
  g_assert_no_error(error);
  g_assert_true(philatelist_tag_attach_to_stamp(&config, stamp_id, "region", "china", NULL, &error));
  g_assert_no_error(error);

  g_assert_true(philatelist_gemini_dispatch_path(&config, "/search/china", &response));
  g_assert_cmpuint(response.status_code, ==, 20);
  g_assert_nonnull(g_strstr_len(response.body, -1, "China 1897"));
  g_assert_nonnull(g_strstr_len(response.body, -1, "Red Revenue"));

  philatelist_gemini_response_clear(&response);
  clear_inline_config(&config);
  g_assert_cmpint(g_remove(db_path), ==, 0);
  g_free(db_path);
  g_free(migration_dir);
}

static void
test_dispatches_public_media_image(void)
{
  gchar *db_path = g_build_filename(g_get_tmp_dir(), "philatelist-gemini-media.db", NULL);
  gchar *storage_root = g_build_filename(g_get_tmp_dir(), "philatelist-gemini-media-store", NULL);
  gchar *migration_dir = project_migrations_dir();
  gchar *img_dir = g_build_filename(storage_root, "images", "t", NULL);
  gchar *img_abs = g_build_filename(img_dir, "sample.png", NULL);
  const guint8 png[] = { 0x89, 'P', 'N', 'G', 0x0d, 0x0a, 0x1a, 0x0a };
  const gchar *relpath = "images/t/sample.png";
  PhilatelistConfig config;
  PhilatelistGeminiResponse response = { 0 };
  PhilatelistGeminiResponse missing = { 0 };
  gint64 collection_id = 0;
  gint64 stamp_id = 0;
  gchar *media_path = NULL;
  GError *error = NULL;

  g_remove(db_path);
  init_sqlite_config(&config, db_path, migration_dir);
  config.storage_root_dir = g_strdup(storage_root);
  g_assert_cmpint(g_mkdir_with_parents(img_dir, 0755), ==, 0);
  g_assert_true(g_file_set_contents(img_abs, (const gchar *) png, sizeof(png), &error));
  g_assert_no_error(error);
  g_assert_true(philatelist_migrate_apply_pending(&config, NULL, &error));
  g_assert_no_error(error);
  g_assert_true(philatelist_collection_create(&config, "pub", "Public", "", TRUE, &collection_id, &error));
  g_assert_no_error(error);
  g_assert_true(philatelist_stamp_create(&config, collection_id, "S", "", relpath, &stamp_id, &error));
  g_assert_no_error(error);

  /* 公开收藏的图像：返回二进制图像主体（body_length 携带，二进制安全）。 */
  media_path = g_strdup_printf("/media/%s", relpath);
  g_assert_true(philatelist_gemini_dispatch_path(&config, media_path, &response));
  g_assert_cmpuint(response.status_code, ==, 20);
  g_assert_cmpstr(response.meta, ==, "image/png");
  g_assert_cmpuint((guint) response.body_length, ==, (guint) sizeof(png));
  g_assert_cmpint((guchar) response.body[0], ==, 0x89);

  /* 不存在的图像返回 51，不泄露存在性。 */
  g_assert_true(philatelist_gemini_dispatch_path(&config, "/media/images/t/missing.png", &missing));
  g_assert_cmpuint(missing.status_code, ==, 51);

  philatelist_gemini_response_clear(&response);
  philatelist_gemini_response_clear(&missing);
  g_free(media_path);
  g_remove(img_abs);
  g_free(config.storage_root_dir);
  clear_inline_config(&config);
  g_assert_cmpint(g_remove(db_path), ==, 0);
  g_free(db_path);
  g_free(storage_root);
  g_free(migration_dir);
  g_free(img_dir);
  g_free(img_abs);
}

int
main(int argc, char **argv)
{
  g_test_init(&argc, &argv, NULL);
  g_log_set_always_fatal(G_LOG_LEVEL_ERROR);

  g_test_add_func("/gemini/parse/absolute-uri-into-path", test_parses_absolute_gemini_uri_into_path);
  g_test_add_func("/gemini/parse/rejects-non-gemini-scheme", test_rejects_non_gemini_scheme);
  g_test_add_func("/gemini/dispatch/public-homepage", test_dispatches_public_homepage);
  g_test_add_func("/gemini/dispatch/unknown-path-as-not-found", test_dispatches_unknown_path_as_not_found);
  g_test_add_func("/gemini/dispatch/real-collection-from-database", test_dispatches_real_collection_from_database);
  g_test_add_func("/gemini/dispatch/search-results-from-database", test_dispatches_search_results_from_database);
  g_test_add_func("/gemini/dispatch/public-media-image", test_dispatches_public_media_image);

  return g_test_run();
}
