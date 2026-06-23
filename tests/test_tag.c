#include <glib.h>
#include <glib/gstdio.h>

#include "philata/collection.h"
#include "philata/migrate.h"
#include "philata/stamp.h"
#include "philata/tag.h"

static void
init_sqlite_config(PhilataConfig *config,
                   const gchar *db_path,
                   const gchar *migration_dir)
{
  memset(config, 0, sizeof(*config));
  config->db_backend = PHILATA_DB_BACKEND_SQLITE;
  config->sqlite_path = g_strdup(db_path);
  config->migration_dir = g_strdup(migration_dir);
  config->template_system_dirs = g_ptr_array_new_with_free_func(g_free);
  config->template_compiled_cache_enabled = TRUE;
  config->template_render_cache_enabled = TRUE;
  config->template_render_cache_entries = 16;
  config->template_render_cache_ttl_sec = 60;
}

static void
clear_inline_config(PhilataConfig *config)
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
test_attach_tag_and_list_tags_for_stamp(void)
{
  gchar *db_path = g_build_filename(g_get_tmp_dir(), "philata-tag-list.db", NULL);
  gchar *migration_dir = project_migrations_dir();
  PhilataConfig config;
  gint64 collection_id = 0;
  gint64 stamp_id = 0;
  GPtrArray *tags = NULL;
  GError *error = NULL;

  g_remove(db_path);
  init_sqlite_config(&config, db_path, migration_dir);
  g_assert_true(philata_migrate_apply_pending(&config, NULL, &error));
  g_assert_no_error(error);
  g_assert_true(philata_collection_create(&config,
                                              "china-1897",
                                              "China 1897",
                                              "Public collection",
                                              TRUE,
                                              &collection_id,
                                              &error));
  g_assert_no_error(error);
  g_assert_true(philata_stamp_create(&config,
                                         collection_id,
                                         "Red Revenue",
                                         "",
                                         "",
                                         &stamp_id,
                                         &error));
  g_assert_no_error(error);

  g_assert_true(philata_tag_attach_to_stamp(&config, stamp_id, "region", "china", NULL, &error));
  g_assert_no_error(error);
  g_assert_true(philata_tag_attach_to_stamp(&config, stamp_id, "era", "qing", NULL, &error));
  g_assert_no_error(error);

  tags = philata_tag_list_for_stamp(&config, stamp_id, &error);
  g_assert_no_error(error);
  g_assert_nonnull(tags);
  g_assert_cmpuint(tags->len, ==, 2);
  g_ptr_array_unref(tags);

  clear_inline_config(&config);
  g_assert_cmpint(g_remove(db_path), ==, 0);
  g_free(db_path);
  g_free(migration_dir);
}

static void
test_detach_tag_from_stamp(void)
{
  gchar *db_path = g_build_filename(g_get_tmp_dir(), "philata-tag-detach.db", NULL);
  gchar *migration_dir = project_migrations_dir();
  PhilataConfig config;
  gint64 collection_id = 0;
  gint64 stamp_id = 0;
  GPtrArray *tags = NULL;
  PhilataTag *remaining = NULL;
  GError *error = NULL;

  g_remove(db_path);
  init_sqlite_config(&config, db_path, migration_dir);
  g_assert_true(philata_migrate_apply_pending(&config, NULL, &error));
  g_assert_no_error(error);
  g_assert_true(philata_collection_create(&config,
                                              "china-1897",
                                              "China 1897",
                                              "Public collection",
                                              TRUE,
                                              &collection_id,
                                              &error));
  g_assert_no_error(error);
  g_assert_true(philata_stamp_create(&config,
                                         collection_id,
                                         "Red Revenue",
                                         "",
                                         "",
                                         &stamp_id,
                                         &error));
  g_assert_no_error(error);

  /* 先挂上两个标签 */
  g_assert_true(philata_tag_attach_to_stamp(&config, stamp_id, "region", "china", NULL, &error));
  g_assert_no_error(error);
  g_assert_true(philata_tag_attach_to_stamp(&config, stamp_id, "era", "qing", NULL, &error));
  g_assert_no_error(error);

  /* 解除其中一个标签的关联，应只剩另一个 */
  g_assert_true(philata_tag_detach_from_stamp(&config, stamp_id, "region", "china", &error));
  g_assert_no_error(error);

  tags = philata_tag_list_for_stamp(&config, stamp_id, &error);
  g_assert_no_error(error);
  g_assert_nonnull(tags);
  g_assert_cmpuint(tags->len, ==, 1);
  remaining = g_ptr_array_index(tags, 0);
  g_assert_cmpstr(remaining->category, ==, "era");
  g_assert_cmpstr(remaining->value, ==, "qing");
  g_ptr_array_unref(tags);

  /* 重复解除同一标签应幂等成功 */
  g_assert_true(philata_tag_detach_from_stamp(&config, stamp_id, "region", "china", &error));
  g_assert_no_error(error);

  /* 解除一个从未存在过的标签也应幂等成功 */
  g_assert_true(philata_tag_detach_from_stamp(&config, stamp_id, "topic", "missing", &error));
  g_assert_no_error(error);

  clear_inline_config(&config);
  g_assert_cmpint(g_remove(db_path), ==, 0);
  g_free(db_path);
  g_free(migration_dir);
}

static void
test_find_tag_and_list_public_stamps_by_tag(void)
{
  gchar *db_path = g_build_filename(g_get_tmp_dir(), "philata-tag-browse.db", NULL);
  gchar *migration_dir = project_migrations_dir();
  PhilataConfig config;
  gint64 public_collection_id = 0;
  gint64 private_collection_id = 0;
  gint64 public_stamp_id = 0;
  gint64 private_stamp_id = 0;
  PhilataTag *tag = NULL;
  GPtrArray *stamps = NULL;
  GError *error = NULL;

  g_remove(db_path);
  init_sqlite_config(&config, db_path, migration_dir);
  g_assert_true(philata_migrate_apply_pending(&config, NULL, &error));
  g_assert_no_error(error);
  g_assert_true(philata_collection_create(&config,
                                              "china-1897",
                                              "China 1897",
                                              "Public collection",
                                              TRUE,
                                              &public_collection_id,
                                              &error));
  g_assert_no_error(error);
  g_assert_true(philata_collection_create(&config,
                                              "private-album",
                                              "Private Album",
                                              "Private collection",
                                              FALSE,
                                              &private_collection_id,
                                              &error));
  g_assert_no_error(error);
  g_assert_true(philata_stamp_create(&config,
                                         public_collection_id,
                                         "Red Revenue",
                                         "",
                                         "",
                                         &public_stamp_id,
                                         &error));
  g_assert_no_error(error);
  g_assert_true(philata_stamp_create(&config,
                                         private_collection_id,
                                         "Private Stamp",
                                         "",
                                         "",
                                         &private_stamp_id,
                                         &error));
  g_assert_no_error(error);
  g_assert_true(philata_tag_attach_to_stamp(&config, public_stamp_id, "region", "china", NULL, &error));
  g_assert_no_error(error);
  g_assert_true(philata_tag_attach_to_stamp(&config, private_stamp_id, "region", "china", NULL, &error));
  g_assert_no_error(error);

  g_assert_true(philata_tag_find(&config, "region", "china", &tag, &error));
  g_assert_no_error(error);
  g_assert_nonnull(tag);
  g_assert_cmpstr(tag->category, ==, "region");
  g_assert_cmpstr(tag->value, ==, "china");
  philata_tag_free(tag);

  stamps = philata_tag_list_public_stamps(&config, "region", "china", &error);
  g_assert_no_error(error);
  g_assert_nonnull(stamps);
  g_assert_cmpuint(stamps->len, ==, 1);
  g_assert_cmpstr(((PhilataStamp *) g_ptr_array_index(stamps, 0))->title, ==, "Red Revenue");
  g_ptr_array_unref(stamps);

  clear_inline_config(&config);
  g_assert_cmpint(g_remove(db_path), ==, 0);
  g_free(db_path);
  g_free(migration_dir);
}

static void
test_rejects_invalid_tag_input_and_missing_stamp(void)
{
  gchar *db_path = g_build_filename(g_get_tmp_dir(), "philata-tag-invalid.db", NULL);
  gchar *migration_dir = project_migrations_dir();
  PhilataConfig config;
  GError *error = NULL;

  g_remove(db_path);
  init_sqlite_config(&config, db_path, migration_dir);
  g_assert_true(philata_migrate_apply_pending(&config, NULL, &error));
  g_assert_no_error(error);

  g_assert_false(philata_tag_attach_to_stamp(&config, 999, "region", "china", NULL, &error));
  g_assert_error(error, PHILATA_TAG_ERROR, PHILATA_TAG_ERROR_STAMP_NOT_FOUND);
  g_clear_error(&error);

  g_assert_true(philata_collection_create(&config,
                                              "china-1897",
                                              "China 1897",
                                              "Public collection",
                                              TRUE,
                                              NULL,
                                              &error));
  g_assert_no_error(error);
  g_assert_true(philata_stamp_create(&config,
                                         1,
                                         "Red Revenue",
                                         "",
                                         "",
                                         NULL,
                                         &error));
  g_assert_no_error(error);
  g_assert_false(philata_tag_attach_to_stamp(&config, 1, "Bad Category", "china", NULL, &error));
  g_assert_error(error, PHILATA_TAG_ERROR, PHILATA_TAG_ERROR_INVALID_CATEGORY);
  g_clear_error(&error);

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

  g_test_add_func("/tag/attach-and-list-for-stamp",
                  test_attach_tag_and_list_tags_for_stamp);
  g_test_add_func("/tag/detach-from-stamp",
                  test_detach_tag_from_stamp);
  g_test_add_func("/tag/find-and-list-public-stamps-by-tag",
                  test_find_tag_and_list_public_stamps_by_tag);
  g_test_add_func("/tag/rejects-invalid-input-and-missing-stamp",
                  test_rejects_invalid_tag_input_and_missing_stamp);

  return g_test_run();
}
