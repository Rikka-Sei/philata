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
test_create_stamp_and_list_for_collection(void)
{
  gchar *db_path = g_build_filename(g_get_tmp_dir(), "philata-stamp-list.db", NULL);
  gchar *migration_dir = project_migrations_dir();
  PhilataConfig config;
  GPtrArray *stamps = NULL;
  gint64 collection_id = 0;
  gint64 stamp_id = 0;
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
                                         "Classic overprint issue",
                                         "/images/red-revenue.jpg",
                                         &stamp_id,
                                         &error));
  g_assert_no_error(error);
  g_assert_cmpint(stamp_id > 0, ==, 1);

  stamps = philata_stamp_list_for_collection(&config, collection_id, &error);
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
test_get_public_stamp_by_id_respects_collection_visibility(void)
{
  gchar *db_path = g_build_filename(g_get_tmp_dir(), "philata-stamp-public.db", NULL);
  gchar *migration_dir = project_migrations_dir();
  PhilataConfig config;
  gint64 public_collection_id = 0;
  gint64 private_collection_id = 0;
  gint64 public_stamp_id = 0;
  gint64 private_stamp_id = 0;
  PhilataStamp *stamp = NULL;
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
                                         "Classic overprint issue",
                                         "",
                                         &public_stamp_id,
                                         &error));
  g_assert_no_error(error);
  g_assert_true(philata_stamp_create(&config,
                                         private_collection_id,
                                         "Private Stamp",
                                         "Not public",
                                         "",
                                         &private_stamp_id,
                                         &error));
  g_assert_no_error(error);

  g_assert_true(philata_stamp_get_public_by_id(&config, public_stamp_id, &stamp, &error));
  g_assert_no_error(error);
  g_assert_nonnull(stamp);
  g_assert_cmpstr(stamp->title, ==, "Red Revenue");
  philata_stamp_free(stamp);

  stamp = NULL;
  g_assert_true(philata_stamp_get_public_by_id(&config, private_stamp_id, &stamp, &error));
  g_assert_no_error(error);
  g_assert_null(stamp);

  clear_inline_config(&config);
  g_assert_cmpint(g_remove(db_path), ==, 0);
  g_free(db_path);
  g_free(migration_dir);
}

static void
test_rejects_missing_collection_and_invalid_title(void)
{
  gchar *db_path = g_build_filename(g_get_tmp_dir(), "philata-stamp-invalid.db", NULL);
  gchar *migration_dir = project_migrations_dir();
  PhilataConfig config;
  GError *error = NULL;

  g_remove(db_path);
  init_sqlite_config(&config, db_path, migration_dir);
  g_assert_true(philata_migrate_apply_pending(&config, NULL, &error));
  g_assert_no_error(error);

  g_assert_false(philata_stamp_create(&config,
                                          999,
                                          "Ghost Stamp",
                                          "",
                                          "",
                                          NULL,
                                          &error));
  g_assert_error(error, PHILATA_STAMP_ERROR, PHILATA_STAMP_ERROR_COLLECTION_NOT_FOUND);
  g_clear_error(&error);

  g_assert_true(philata_collection_create(&config,
                                              "china-1897",
                                              "China 1897",
                                              "Public collection",
                                              TRUE,
                                              NULL,
                                              &error));
  g_assert_no_error(error);
  g_assert_false(philata_stamp_create(&config,
                                          1,
                                          "   ",
                                          "",
                                          "",
                                          NULL,
                                          &error));
  g_assert_error(error, PHILATA_STAMP_ERROR, PHILATA_STAMP_ERROR_INVALID_TITLE);
  g_clear_error(&error);

  clear_inline_config(&config);
  g_assert_cmpint(g_remove(db_path), ==, 0);
  g_free(db_path);
  g_free(migration_dir);
}

static void
test_image_visibility_reflects_collection(void)
{
  gchar *db_path = g_build_filename(g_get_tmp_dir(), "philata-stamp-visibility.db", NULL);
  gchar *migration_dir = project_migrations_dir();
  PhilataConfig config;
  gint64 public_collection_id = 0;
  gint64 private_collection_id = 0;
  gboolean found = FALSE;
  gboolean is_public = FALSE;
  gint64 owner_collection_id = 0;
  GError *error = NULL;

  g_remove(db_path);
  init_sqlite_config(&config, db_path, migration_dir);
  g_assert_true(philata_migrate_apply_pending(&config, NULL, &error));
  g_assert_no_error(error);
  g_assert_true(philata_collection_create(&config, "china-1897", "China 1897",
                                              "Public", TRUE, &public_collection_id, &error));
  g_assert_no_error(error);
  g_assert_true(philata_collection_create(&config, "private-album", "Private Album",
                                              "Private", FALSE, &private_collection_id, &error));
  g_assert_no_error(error);
  g_assert_true(philata_stamp_create(&config, public_collection_id, "Public Stamp",
                                         "", "images/2024/01/pub.jpg", NULL, &error));
  g_assert_no_error(error);
  g_assert_true(philata_stamp_create(&config, private_collection_id, "Private Stamp",
                                         "", "images/2024/01/priv.jpg", NULL, &error));
  g_assert_no_error(error);

  g_assert_true(philata_stamp_image_visibility(&config, "images/2024/01/pub.jpg",
                                                   &found, &is_public, &owner_collection_id, &error));
  g_assert_no_error(error);
  g_assert_true(found);
  g_assert_true(is_public);
  g_assert_cmpint(owner_collection_id, ==, public_collection_id);

  found = FALSE;
  is_public = TRUE;
  owner_collection_id = 0;
  g_assert_true(philata_stamp_image_visibility(&config, "images/2024/01/priv.jpg",
                                                   &found, &is_public, &owner_collection_id, &error));
  g_assert_no_error(error);
  g_assert_true(found);
  g_assert_false(is_public);
  g_assert_cmpint(owner_collection_id, ==, private_collection_id);

  found = TRUE;
  g_assert_true(philata_stamp_image_visibility(&config, "images/2024/01/missing.jpg",
                                                   &found, &is_public, &owner_collection_id, &error));
  g_assert_no_error(error);
  g_assert_false(found);

  clear_inline_config(&config);
  g_assert_cmpint(g_remove(db_path), ==, 0);
  g_free(db_path);
  g_free(migration_dir);
}

static void
test_set_and_get_stamp_exif(void)
{
  gchar *db_path = g_build_filename(g_get_tmp_dir(), "philata-stamp-exif.db", NULL);
  gchar *migration_dir = project_migrations_dir();
  PhilataConfig config;
  gint64 collection_id = 0;
  gint64 stamp_id = 0;
  PhilataStamp *stamp = NULL;
  PhilataExif exif;
  GError *error = NULL;

  g_remove(db_path);
  init_sqlite_config(&config, db_path, migration_dir);
  g_assert_true(philata_migrate_apply_pending(&config, NULL, &error));
  g_assert_no_error(error);
  g_assert_true(philata_collection_create(&config, "exif-album", "EXIF Album",
                                              "", TRUE, &collection_id, &error));
  g_assert_no_error(error);
  g_assert_true(philata_stamp_create(&config, collection_id, "Stamp",
                                         "desc", "img.jpg", &stamp_id, &error));
  g_assert_no_error(error);

  /* 写入 EXIF，再读回核对；默认不公开的 GPS 字段也应持久化，供管理员查看。 */
  memset(&exif, 0, sizeof(exif));
  exif.taken_at = (gchar *) "2024:06:01 10:30:00";
  exif.camera_make = (gchar *) "Canon";
  exif.camera_model = (gchar *) "EOS R5";
  exif.gps_latitude = (gchar *) "31/1, 14/1, 0/1";
  exif.gps_longitude = (gchar *) "121/1, 28/1, 0/1";
  g_assert_true(philata_stamp_set_exif(&config, stamp_id, &exif, &error));
  g_assert_no_error(error);

  g_assert_true(philata_stamp_get_by_id(&config, stamp_id, &stamp, &error));
  g_assert_no_error(error);
  g_assert_nonnull(stamp);
  g_assert_cmpstr(stamp->exif_taken_at, ==, "2024:06:01 10:30:00");
  g_assert_cmpstr(stamp->exif_camera_make, ==, "Canon");
  g_assert_cmpstr(stamp->exif_camera_model, ==, "EOS R5");
  g_assert_cmpstr(stamp->exif_gps_latitude, ==, "31/1, 14/1, 0/1");
  g_assert_cmpstr(stamp->exif_gps_longitude, ==, "121/1, 28/1, 0/1");

  philata_stamp_free(stamp);
  clear_inline_config(&config);
  g_assert_cmpint(g_remove(db_path), ==, 0);
  g_free(db_path);
  g_free(migration_dir);
}

static void
test_update_stamp_changes_title_and_description(void)
{
  gchar *db_path = g_build_filename(g_get_tmp_dir(), "philata-stamp-update.db", NULL);
  gchar *migration_dir = project_migrations_dir();
  PhilataConfig config;
  gint64 collection_id = 0;
  gint64 stamp_id = 0;
  PhilataStamp *stamp = NULL;
  GError *error = NULL;

  g_remove(db_path);
  init_sqlite_config(&config, db_path, migration_dir);
  g_assert_true(philata_migrate_apply_pending(&config, NULL, &error));
  g_assert_no_error(error);
  g_assert_true(philata_collection_create(&config, "china-1897", "China 1897",
                                              "", TRUE, &collection_id, &error));
  g_assert_no_error(error);
  g_assert_true(philata_stamp_create(&config, collection_id, "Old Title",
                                         "Old desc", "images/2024/old.jpg",
                                         &stamp_id, &error));
  g_assert_no_error(error);

  /* 更新标题与描述：成功后 get 应读到新值，image_path 不应被改动。 */
  g_assert_true(philata_stamp_update(&config, stamp_id, "New Title", "New desc", &error));
  g_assert_no_error(error);

  g_assert_true(philata_stamp_get_by_id(&config, stamp_id, &stamp, &error));
  g_assert_no_error(error);
  g_assert_nonnull(stamp);
  g_assert_cmpstr(stamp->title, ==, "New Title");
  g_assert_cmpstr(stamp->description, ==, "New desc");
  g_assert_cmpstr(stamp->image_path, ==, "images/2024/old.jpg");
  philata_stamp_free(stamp);

  /* 空白标题应被拒绝并报 INVALID_TITLE。 */
  g_assert_false(philata_stamp_update(&config, stamp_id, "   ", "x", &error));
  g_assert_error(error, PHILATA_STAMP_ERROR, PHILATA_STAMP_ERROR_INVALID_TITLE);
  g_clear_error(&error);

  clear_inline_config(&config);
  g_assert_cmpint(g_remove(db_path), ==, 0);
  g_free(db_path);
  g_free(migration_dir);
}

static void
test_delete_stamp_removes_record_and_tag_links(void)
{
  gchar *db_path = g_build_filename(g_get_tmp_dir(), "philata-stamp-delete.db", NULL);
  gchar *migration_dir = project_migrations_dir();
  PhilataConfig config;
  gint64 collection_id = 0;
  gint64 stamp_id = 0;
  gint64 tag_id = 0;
  GPtrArray *stamps = NULL;
  GPtrArray *tags = NULL;
  GError *error = NULL;

  g_remove(db_path);
  init_sqlite_config(&config, db_path, migration_dir);
  g_assert_true(philata_migrate_apply_pending(&config, NULL, &error));
  g_assert_no_error(error);
  g_assert_true(philata_collection_create(&config, "china-1897", "China 1897",
                                              "", TRUE, &collection_id, &error));
  g_assert_no_error(error);
  /* image_path 留空，跳过磁盘文件删除，专注校验数据库级联。 */
  g_assert_true(philata_stamp_create(&config, collection_id, "Doomed Stamp",
                                         "", "", &stamp_id, &error));
  g_assert_no_error(error);
  g_assert_true(philata_tag_attach_to_stamp(&config, stamp_id, "country", "china",
                                                &tag_id, &error));
  g_assert_no_error(error);

  /* 删除前：标签关联存在。 */
  tags = philata_tag_list_for_stamp(&config, stamp_id, &error);
  g_assert_no_error(error);
  g_assert_nonnull(tags);
  g_assert_cmpuint(tags->len, ==, 1);
  g_ptr_array_unref(tags);

  g_assert_true(philata_stamp_delete(&config, stamp_id, &error));
  g_assert_no_error(error);

  /* 删除后：列表里不再有该邮票。 */
  stamps = philata_stamp_list_for_collection(&config, collection_id, &error);
  g_assert_no_error(error);
  g_assert_nonnull(stamps);
  g_assert_cmpuint(stamps->len, ==, 0);
  g_ptr_array_unref(stamps);

  /* 删除后：标签关联也已清除。 */
  tags = philata_tag_list_for_stamp(&config, stamp_id, &error);
  g_assert_no_error(error);
  g_assert_nonnull(tags);
  g_assert_cmpuint(tags->len, ==, 0);
  g_ptr_array_unref(tags);

  /* 再次删除不存在的邮票应幂等成功。 */
  g_assert_true(philata_stamp_delete(&config, stamp_id, &error));
  g_assert_no_error(error);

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

  g_test_add_func("/stamp/create-and-list-for-collection",
                  test_create_stamp_and_list_for_collection);
  g_test_add_func("/stamp/get-public-by-id-respects-collection-visibility",
                  test_get_public_stamp_by_id_respects_collection_visibility);
  g_test_add_func("/stamp/rejects-missing-collection-and-invalid-title",
                  test_rejects_missing_collection_and_invalid_title);
  g_test_add_func("/stamp/image-visibility-reflects-collection",
                  test_image_visibility_reflects_collection);
  g_test_add_func("/stamp/set-and-get-exif",
                  test_set_and_get_stamp_exif);
  g_test_add_func("/stamp/update-changes-title-and-description",
                  test_update_stamp_changes_title_and_description);
  g_test_add_func("/stamp/delete-removes-record-and-tag-links",
                  test_delete_stamp_removes_record_and_tag_links);

  return g_test_run();
}
