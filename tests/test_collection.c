#include <glib.h>
#include <glib/gstdio.h>

#include "philatelist/collection.h"
#include "philatelist/migrate.h"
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
test_create_and_list_public_collections(void)
{
  gchar *db_path = g_build_filename(g_get_tmp_dir(), "philatelist-collection-public.db", NULL);
  gchar *migration_dir = project_migrations_dir();
  PhilatelistConfig config;
  GPtrArray *collections = NULL;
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
                                              NULL,
                                              &error));
  g_assert_no_error(error);
  g_assert_true(philatelist_collection_create(&config,
                                              "private-album",
                                              "Private Album",
                                              "Should stay private",
                                              FALSE,
                                              NULL,
                                              &error));
  g_assert_no_error(error);

  collections = philatelist_collection_list_public(&config, &error);
  g_assert_no_error(error);
  g_assert_nonnull(collections);
  g_assert_cmpuint(collections->len, ==, 1);
  g_assert_cmpstr(((PhilatelistCollection *) g_ptr_array_index(collections, 0))->slug, ==, "china-1897");
  g_ptr_array_unref(collections);

  clear_inline_config(&config);
  g_assert_cmpint(g_remove(db_path), ==, 0);
  g_free(db_path);
  g_free(migration_dir);
}

static void
test_get_collection_by_slug_and_list_all(void)
{
  gchar *db_path = g_build_filename(g_get_tmp_dir(), "philatelist-collection-detail.db", NULL);
  gchar *migration_dir = project_migrations_dir();
  PhilatelistConfig config;
  GPtrArray *collections = NULL;
  PhilatelistCollection *collection = NULL;
  GError *error = NULL;

  g_remove(db_path);
  init_sqlite_config(&config, db_path, migration_dir);
  g_assert_true(philatelist_migrate_apply_pending(&config, NULL, &error));
  g_assert_no_error(error);

  g_assert_true(philatelist_collection_create(&config,
                                              "china-1897",
                                              "China 1897",
                                              "Visible to public",
                                              TRUE,
                                              NULL,
                                              &error));
  g_assert_no_error(error);
  g_assert_true(philatelist_collection_create(&config,
                                              "secret-album",
                                              "Secret Album",
                                              "Hidden from public",
                                              FALSE,
                                              NULL,
                                              &error));
  g_assert_no_error(error);

  collections = philatelist_collection_list_all(&config, &error);
  g_assert_no_error(error);
  g_assert_nonnull(collections);
  g_assert_cmpuint(collections->len, ==, 2);
  g_ptr_array_unref(collections);

  g_assert_true(philatelist_collection_get_public_by_slug(&config, "china-1897", &collection, &error));
  g_assert_no_error(error);
  g_assert_nonnull(collection);
  g_assert_cmpstr(collection->title, ==, "China 1897");
  philatelist_collection_free(collection);

  collection = NULL;
  g_assert_true(philatelist_collection_get_public_by_slug(&config, "secret-album", &collection, &error));
  g_assert_no_error(error);
  g_assert_null(collection);

  g_assert_true(philatelist_collection_get_by_slug(&config, "secret-album", &collection, &error));
  g_assert_no_error(error);
  g_assert_nonnull(collection);
  g_assert_false(collection->is_public);
  philatelist_collection_free(collection);

  clear_inline_config(&config);
  g_assert_cmpint(g_remove(db_path), ==, 0);
  g_free(db_path);
  g_free(migration_dir);
}

static void
test_rejects_duplicate_and_invalid_slug(void)
{
  gchar *db_path = g_build_filename(g_get_tmp_dir(), "philatelist-collection-invalid.db", NULL);
  gchar *migration_dir = project_migrations_dir();
  PhilatelistConfig config;
  GError *error = NULL;

  g_remove(db_path);
  init_sqlite_config(&config, db_path, migration_dir);
  g_assert_true(philatelist_migrate_apply_pending(&config, NULL, &error));
  g_assert_no_error(error);

  g_assert_false(philatelist_collection_create(&config,
                                               "Bad Slug",
                                               "Bad Slug",
                                               "",
                                               TRUE,
                                               NULL,
                                               &error));
  g_assert_error(error, PHILATELIST_COLLECTION_ERROR, PHILATELIST_COLLECTION_ERROR_INVALID_SLUG);
  g_clear_error(&error);

  g_assert_true(philatelist_collection_create(&config,
                                              "china-1897",
                                              "China 1897",
                                              "",
                                              TRUE,
                                              NULL,
                                              &error));
  g_assert_no_error(error);
  g_assert_false(philatelist_collection_create(&config,
                                               "china-1897",
                                               "China Duplicate",
                                               "",
                                               TRUE,
                                               NULL,
                                               &error));
  g_assert_error(error, PHILATELIST_COLLECTION_ERROR, PHILATELIST_COLLECTION_ERROR_ALREADY_EXISTS);
  g_clear_error(&error);

  clear_inline_config(&config);
  g_assert_cmpint(g_remove(db_path), ==, 0);
  g_free(db_path);
  g_free(migration_dir);
}

static void
test_updates_existing_collection_and_rejects_duplicate_slug(void)
{
  gchar *db_path = g_build_filename(g_get_tmp_dir(), "philatelist-collection-update.db", NULL);
  gchar *migration_dir = project_migrations_dir();
  PhilatelistConfig config;
  PhilatelistCollection *collection = NULL;
  gboolean updated = FALSE;
  GError *error = NULL;

  g_remove(db_path);
  init_sqlite_config(&config, db_path, migration_dir);
  g_assert_true(philatelist_migrate_apply_pending(&config, NULL, &error));
  g_assert_no_error(error);

  g_assert_true(philatelist_collection_create(&config,
                                              "china-1897",
                                              "China 1897",
                                              "Initial description",
                                              TRUE,
                                              NULL,
                                              &error));
  g_assert_no_error(error);
  g_assert_true(philatelist_collection_create(&config,
                                              "japan-1900",
                                              "Japan 1900",
                                              "",
                                              FALSE,
                                              NULL,
                                              &error));
  g_assert_no_error(error);

  gboolean ok = philatelist_collection_update(&config,
                                              "china-1897",
                                              "china-revenue",
                                              "China Revenue",
                                              "Updated description",
                                              FALSE,
                                              &updated,
                                              &error);
  if (!ok && error != NULL) {
    g_printerr("collection update error: %s\n", error->message);
  } else if (!ok) {
    g_printerr("collection update error: no error object provided\n");
  }
  g_assert_true(ok);
  g_assert_no_error(error);
  g_assert_true(updated);

  g_assert_true(philatelist_collection_get_by_slug(&config, "china-revenue", &collection, &error));
  g_assert_no_error(error);
  g_assert_nonnull(collection);
  g_assert_cmpstr(collection->title, ==, "China Revenue");
  g_assert_cmpstr(collection->description, ==, "Updated description");
  g_assert_false(collection->is_public);
  philatelist_collection_free(collection);

  updated = FALSE;
  g_assert_false(philatelist_collection_update(&config,
                                               "china-revenue",
                                               "japan-1900",
                                               "Clash",
                                               "",
                                               TRUE,
                                               &updated,
                                               &error));
  g_assert_error(error, PHILATELIST_COLLECTION_ERROR, PHILATELIST_COLLECTION_ERROR_ALREADY_EXISTS);
  g_clear_error(&error);

  clear_inline_config(&config);
  g_assert_cmpint(g_remove(db_path), ==, 0);
  g_free(db_path);
  g_free(migration_dir);
}

static void
test_deletes_collection_and_its_stamps(void)
{
  gchar *db_path = g_build_filename(g_get_tmp_dir(), "philatelist-collection-delete.db", NULL);
  gchar *migration_dir = project_migrations_dir();
  PhilatelistConfig config;
  PhilatelistCollection *collection = NULL;
  GPtrArray *stamps = NULL;
  gint64 collection_id = 0;
  gint64 stamp_id = 0;
  gboolean deleted = FALSE;
  GError *error = NULL;

  g_remove(db_path);
  init_sqlite_config(&config, db_path, migration_dir);
  g_assert_true(philatelist_migrate_apply_pending(&config, NULL, &error));
  g_assert_no_error(error);

  g_assert_true(philatelist_collection_create(&config,
                                              "china-1897",
                                              "China 1897",
                                              "Has stamps",
                                              TRUE,
                                              &collection_id,
                                              &error));
  g_assert_no_error(error);
  g_assert_true(philatelist_stamp_create(&config,
                                         collection_id,
                                         "Red Revenue",
                                         "Classic issue",
                                         "images/red.jpg",
                                         &stamp_id,
                                         &error));
  g_assert_no_error(error);
  g_assert_true(philatelist_tag_attach_to_stamp(&config, stamp_id, "region", "china", NULL, &error));
  g_assert_no_error(error);

  g_assert_true(philatelist_collection_delete(&config, "china-1897", &deleted, &error));
  g_assert_no_error(error);
  g_assert_true(deleted);

  g_assert_true(philatelist_collection_get_by_slug(&config, "china-1897", &collection, &error));
  g_assert_no_error(error);
  g_assert_null(collection);

  stamps = philatelist_stamp_list_for_collection(&config, collection_id, &error);
  g_assert_no_error(error);
  g_assert_nonnull(stamps);
  g_assert_cmpuint(stamps->len, ==, 0);
  g_ptr_array_unref(stamps);

  clear_inline_config(&config);
  g_assert_cmpint(g_remove(db_path), ==, 0);
  g_free(db_path);
  g_free(migration_dir);
}

static void
test_records_collection_revisions_and_restores_previous_version(void)
{
  gchar *db_path = g_build_filename(g_get_tmp_dir(), "philatelist-collection-revision.db", NULL);
  gchar *migration_dir = project_migrations_dir();
  PhilatelistConfig config;
  GPtrArray *revisions = NULL;
  PhilatelistCollection *collection = NULL;
  gboolean updated = FALSE;
  gboolean restored = FALSE;
  GError *error = NULL;

  g_remove(db_path);
  init_sqlite_config(&config, db_path, migration_dir);
  g_assert_true(philatelist_migrate_apply_pending(&config, NULL, &error));
  g_assert_no_error(error);

  g_assert_true(philatelist_collection_create(&config,
                                              "china-1897",
                                              "China 1897",
                                              "Original description",
                                              TRUE,
                                              NULL,
                                              &error));
  g_assert_no_error(error);
  g_assert_true(philatelist_collection_update(&config,
                                              "china-1897",
                                              "china-revenue",
                                              "China Revenue",
                                              "Updated description",
                                              FALSE,
                                              &updated,
                                              &error));
  g_assert_no_error(error);
  g_assert_true(updated);

  revisions = philatelist_collection_revision_list(&config, "china-revenue", &error);
  g_assert_no_error(error);
  g_assert_nonnull(revisions);
  g_assert_cmpuint(revisions->len, ==, 2);
  g_assert_cmpstr(((PhilatelistCollectionRevision *) g_ptr_array_index(revisions, 0))->revision_action, ==, "update");
  g_assert_cmpstr(((PhilatelistCollectionRevision *) g_ptr_array_index(revisions, 1))->revision_action, ==, "create");

  g_assert_true(philatelist_collection_restore_revision(&config,
                                                        ((PhilatelistCollectionRevision *) g_ptr_array_index(revisions, 1))->id,
                                                        &restored,
                                                        &error));
  g_assert_no_error(error);
  g_assert_true(restored);
  g_ptr_array_unref(revisions);

  g_assert_true(philatelist_collection_get_by_slug(&config, "china-1897", &collection, &error));
  g_assert_no_error(error);
  g_assert_nonnull(collection);
  g_assert_cmpstr(collection->title, ==, "China 1897");
  g_assert_cmpstr(collection->description, ==, "Original description");
  g_assert_true(collection->is_public);
  philatelist_collection_free(collection);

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

  g_test_add_func("/collection/create-and-list-public",
                  test_create_and_list_public_collections);
  g_test_add_func("/collection/get-by-slug-and-list-all",
                  test_get_collection_by_slug_and_list_all);
  g_test_add_func("/collection/rejects-duplicate-and-invalid-slug",
                  test_rejects_duplicate_and_invalid_slug);
  g_test_add_func("/collection/updates-existing-and-rejects-duplicate-slug",
                  test_updates_existing_collection_and_rejects_duplicate_slug);
  g_test_add_func("/collection/deletes-collection-and-its-stamps",
                  test_deletes_collection_and_its_stamps);
  g_test_add_func("/collection/records-revisions-and-restores-previous-version",
                  test_records_collection_revisions_and_restores_previous_version);

  return g_test_run();
}
