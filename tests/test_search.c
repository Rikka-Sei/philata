#include <glib.h>
#include <glib/gstdio.h>

#include "philatelist/collection.h"
#include "philatelist/migrate.h"
#include "philatelist/search.h"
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
test_search_matches_public_collections_stamps_and_tags(void)
{
  gchar *db_path = g_build_filename(g_get_tmp_dir(), "philatelist-search-public.db", NULL);
  gchar *migration_dir = project_migrations_dir();
  PhilatelistConfig config;
  PhilatelistSearchResults *results = NULL;
  gint64 collection_id = 0;
  gint64 stamp_id = 0;
  gboolean ok = FALSE;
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

  ok = philatelist_search_public(&config, "china", 1, 0, &results, &error);
  if (!ok && error != NULL) {
    g_printerr("search error: %s\n", error->message);
  }
  g_assert_true(ok);
  g_assert_no_error(error);
  g_assert_nonnull(results);
  g_assert_cmpuint(results->collections->len, ==, 1);
  g_assert_cmpuint(results->stamps->len, ==, 1);
  g_assert_cmpstr(((PhilatelistCollection *) g_ptr_array_index(results->collections, 0))->slug, ==, "china-1897");
  g_assert_cmpstr(((PhilatelistStamp *) g_ptr_array_index(results->stamps, 0))->title, ==, "Red Revenue");
  g_assert_cmpuint(results->total, ==, 1);
  g_assert_cmpuint(results->page, ==, 1);
  g_assert_cmpuint(results->page_size, ==, 24);
  g_assert_cmpuint(results->total_pages, ==, 1);

  philatelist_search_results_free(results);
  clear_inline_config(&config);
  g_assert_cmpint(g_remove(db_path), ==, 0);
  g_free(db_path);
  g_free(migration_dir);
}

static void
test_search_ignores_private_content(void)
{
  gchar *db_path = g_build_filename(g_get_tmp_dir(), "philatelist-search-private.db", NULL);
  gchar *migration_dir = project_migrations_dir();
  PhilatelistConfig config;
  PhilatelistSearchResults *results = NULL;
  gint64 collection_id = 0;
  gint64 stamp_id = 0;
  gboolean ok = FALSE;
  GError *error = NULL;

  g_remove(db_path);
  init_sqlite_config(&config, db_path, migration_dir);
  g_assert_true(philatelist_migrate_apply_pending(&config, NULL, &error));
  g_assert_no_error(error);
  g_assert_true(philatelist_collection_create(&config,
                                              "private-album",
                                              "Private Album",
                                              "Private collection",
                                              FALSE,
                                              &collection_id,
                                              &error));
  g_assert_no_error(error);
  g_assert_true(philatelist_stamp_create(&config,
                                         collection_id,
                                         "Private Stamp",
                                         "Hidden item",
                                         "",
                                         &stamp_id,
                                         &error));
  g_assert_no_error(error);
  g_assert_true(philatelist_tag_attach_to_stamp(&config, stamp_id, "region", "china", NULL, &error));
  g_assert_no_error(error);

  ok = philatelist_search_public(&config, "china", 1, 0, &results, &error);
  if (!ok && error != NULL) {
    g_printerr("search error: %s\n", error->message);
  }
  g_assert_true(ok);
  g_assert_no_error(error);
  g_assert_nonnull(results);
  g_assert_cmpuint(results->collections->len, ==, 0);
  g_assert_cmpuint(results->stamps->len, ==, 0);

  philatelist_search_results_free(results);
  clear_inline_config(&config);
  g_assert_cmpint(g_remove(db_path), ==, 0);
  g_free(db_path);
  g_free(migration_dir);
}

static void
test_search_rejects_empty_query(void)
{
  gchar *db_path = g_build_filename(g_get_tmp_dir(), "philatelist-search-empty.db", NULL);
  gchar *migration_dir = project_migrations_dir();
  PhilatelistConfig config;
  PhilatelistSearchResults *results = NULL;
  GError *error = NULL;

  g_remove(db_path);
  init_sqlite_config(&config, db_path, migration_dir);
  g_assert_true(philatelist_migrate_apply_pending(&config, NULL, &error));
  g_assert_no_error(error);

  g_assert_false(philatelist_search_public(&config, "   ", 1, 0, &results, &error));
  g_assert_error(error, PHILATELIST_SEARCH_ERROR, PHILATELIST_SEARCH_ERROR_INVALID_QUERY);
  g_assert_null(results);
  g_clear_error(&error);

  clear_inline_config(&config);
  g_assert_cmpint(g_remove(db_path), ==, 0);
  g_free(db_path);
  g_free(migration_dir);
}


static void
test_search_paginates_stamp_results(void)
{
  gchar *db_path = g_build_filename(g_get_tmp_dir(), "philatelist-search-pagination.db", NULL);
  gchar *migration_dir = project_migrations_dir();
  PhilatelistConfig config;
  PhilatelistSearchResults *results = NULL;
  gint64 collection_id = 0;
  gboolean ok = FALSE;
  GError *error = NULL;

  g_remove(db_path);
  init_sqlite_config(&config, db_path, migration_dir);
  g_assert_true(philatelist_migrate_apply_pending(&config, NULL, &error));
  g_assert_no_error(error);
  g_assert_true(philatelist_collection_create(&config,
                                             "paging-album",
                                             "Paging Album",
                                             "",
                                             TRUE,
                                             &collection_id,
                                             &error));
  g_assert_no_error(error);
  g_assert_true(philatelist_stamp_create(&config, collection_id, "Alpha Stamp", "", "", NULL, &error));
  g_assert_no_error(error);
  g_assert_true(philatelist_stamp_create(&config, collection_id, "Beta Stamp", "", "", NULL, &error));
  g_assert_no_error(error);
  g_assert_true(philatelist_stamp_create(&config, collection_id, "Gamma Stamp", "", "", NULL, &error));
  g_assert_no_error(error);

  ok = philatelist_search_public(&config, "Stamp", 1, 2, &results, &error);
  g_assert_true(ok);
  g_assert_no_error(error);
  g_assert_nonnull(results);
  g_assert_cmpuint(results->total, ==, 3);
  g_assert_cmpuint(results->page, ==, 1);
  g_assert_cmpuint(results->page_size, ==, 2);
  g_assert_cmpuint(results->total_pages, ==, 2);
  g_assert_cmpuint(results->stamps->len, ==, 2);
  philatelist_search_results_free(results);
  results = NULL;

  ok = philatelist_search_public(&config, "Stamp", 2, 2, &results, &error);
  g_assert_true(ok);
  g_assert_no_error(error);
  g_assert_nonnull(results);
  g_assert_cmpuint(results->total, ==, 3);
  g_assert_cmpuint(results->page, ==, 2);
  g_assert_cmpuint(results->page_size, ==, 2);
  g_assert_cmpuint(results->total_pages, ==, 2);
  g_assert_cmpuint(results->stamps->len, ==, 1);

  philatelist_search_results_free(results);
  clear_inline_config(&config);
  g_assert_cmpint(g_remove(db_path), ==, 0);
  g_free(db_path);
  g_free(migration_dir);
}
int
main(int argc, char **argv)
{
  g_test_init(&argc, &argv, NULL);
  g_log_set_always_fatal(G_LOG_LEVEL_ERROR);

  g_test_add_func("/search/matches-public-collections-stamps-and-tags",
                  test_search_matches_public_collections_stamps_and_tags);
  g_test_add_func("/search/ignores-private-content",
                  test_search_ignores_private_content);
  g_test_add_func("/search/rejects-empty-query",
                  test_search_rejects_empty_query);
  g_test_add_func("/search/paginates-stamp-results",
                  test_search_paginates_stamp_results);

  return g_test_run();
}
