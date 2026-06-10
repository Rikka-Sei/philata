#include <glib.h>
#include <glib/gstdio.h>

#include "philatelist/storage.h"

static const guint8 png_bytes[] = {
  0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a,
  0x00, 0x00, 0x00, 0x0d, 0x49, 0x48, 0x44, 0x52
};

static const guint8 jpeg_bytes[] = {
  0xff, 0xd8, 0xff, 0xe0, 0x00, 0x10, 0x4a, 0x46,
  0x49, 0x46, 0x00, 0x01, 0x02, 0x00, 0x00, 0x01
};

static void
init_storage_config(PhilatelistConfig *config,
                    const gchar *storage_root_dir)
{
  memset(config, 0, sizeof(*config));
  config->storage_root_dir = g_strdup(storage_root_dir);
  config->template_system_dirs = g_ptr_array_new_with_free_func(g_free);
}

static void
clear_inline_config(PhilatelistConfig *config)
{
  g_free(config->storage_root_dir);
  if (config->template_system_dirs != NULL) {
    g_ptr_array_unref(config->template_system_dirs);
  }
}

static void
test_store_png_image_under_storage_root(void)
{
  gchar *root_dir = g_dir_make_tmp("philatelist-storage-XXXXXX", NULL);
  PhilatelistConfig config;
  gchar *relative_path = NULL;
  gchar *absolute_path = NULL;
  gchar *month_dir = NULL;
  gchar *year_dir = NULL;
  gchar *images_dir = NULL;
  gchar *contents = NULL;
  gsize size = 0;
  GError *error = NULL;

  g_assert_nonnull(root_dir);
  init_storage_config(&config, root_dir);

  g_assert_true(philatelist_storage_store_image(&config,
                                                "stamp.png",
                                                png_bytes,
                                                sizeof(png_bytes),
                                                &relative_path,
                                                &error));
  g_assert_no_error(error);
  g_assert_nonnull(relative_path);
  g_assert_nonnull(g_strstr_len(relative_path, -1, ".png"));

  absolute_path = philatelist_storage_absolute_path(&config, relative_path);
  g_assert_true(g_file_test(absolute_path, G_FILE_TEST_EXISTS));
  g_assert_true(g_file_get_contents(absolute_path, &contents, &size, NULL));
  g_assert_cmpuint(size, ==, sizeof(png_bytes));

  month_dir = g_path_get_dirname(absolute_path);
  year_dir = g_path_get_dirname(month_dir);
  images_dir = g_path_get_dirname(year_dir);
  g_assert_cmpint(g_remove(absolute_path), ==, 0);
  g_assert_cmpint(g_rmdir(month_dir), ==, 0);
  g_assert_cmpint(g_rmdir(year_dir), ==, 0);
  g_assert_cmpint(g_rmdir(images_dir), ==, 0);
  g_assert_cmpint(g_rmdir(root_dir), ==, 0);

  g_free(relative_path);
  g_free(absolute_path);
  g_free(contents);
  g_free(month_dir);
  g_free(year_dir);
  g_free(images_dir);
  clear_inline_config(&config);
  g_free(root_dir);
}

static void
test_rejects_dangerous_filename_and_unknown_format(void)
{
  gchar *root_dir = g_dir_make_tmp("philatelist-storage-invalid-XXXXXX", NULL);
  PhilatelistConfig config;
  gchar *relative_path = NULL;
  GError *error = NULL;
  guint8 text_bytes[] = { 'n', 'o', 't', '-', 'a', 'n', '-', 'i', 'm', 'a', 'g', 'e' };

  g_assert_nonnull(root_dir);
  init_storage_config(&config, root_dir);

  g_assert_false(philatelist_storage_store_image(&config,
                                                 "../evil.png",
                                                 png_bytes,
                                                 sizeof(png_bytes),
                                                 &relative_path,
                                                 &error));
  g_assert_error(error, PHILATELIST_STORAGE_ERROR, PHILATELIST_STORAGE_ERROR_INVALID_FILENAME);
  g_clear_error(&error);

  g_assert_false(philatelist_storage_store_image(&config,
                                                 "note.txt",
                                                 text_bytes,
                                                 sizeof(text_bytes),
                                                 &relative_path,
                                                 &error));
  g_assert_error(error, PHILATELIST_STORAGE_ERROR, PHILATELIST_STORAGE_ERROR_UNSUPPORTED_FORMAT);
  g_clear_error(&error);

  clear_inline_config(&config);
  g_free(root_dir);
}

static void
test_store_jpeg_with_generated_name(void)
{
  gchar *root_dir = g_dir_make_tmp("philatelist-storage-jpeg-XXXXXX", NULL);
  PhilatelistConfig config;
  gchar *relative_path = NULL;
  gchar *absolute_path = NULL;
  gchar *month_dir = NULL;
  gchar *year_dir = NULL;
  gchar *images_dir = NULL;
  GError *error = NULL;

  g_assert_nonnull(root_dir);
  init_storage_config(&config, root_dir);

  g_assert_true(philatelist_storage_store_image(&config,
                                                "red-revenue.jpg",
                                                jpeg_bytes,
                                                sizeof(jpeg_bytes),
                                                &relative_path,
                                                &error));
  g_assert_no_error(error);
  g_assert_nonnull(relative_path);
  g_assert_true(g_str_has_prefix(relative_path, "images/"));
  g_assert_true(g_str_has_suffix(relative_path, ".jpg"));

  absolute_path = philatelist_storage_absolute_path(&config, relative_path);
  month_dir = g_path_get_dirname(absolute_path);
  year_dir = g_path_get_dirname(month_dir);
  images_dir = g_path_get_dirname(year_dir);
  g_assert_cmpint(g_remove(absolute_path), ==, 0);
  g_assert_cmpint(g_rmdir(month_dir), ==, 0);
  g_assert_cmpint(g_rmdir(year_dir), ==, 0);
  g_assert_cmpint(g_rmdir(images_dir), ==, 0);
  g_assert_cmpint(g_rmdir(root_dir), ==, 0);

  g_free(relative_path);
  g_free(absolute_path);
  g_free(month_dir);
  g_free(year_dir);
  g_free(images_dir);
  clear_inline_config(&config);
  g_free(root_dir);
}

static void
test_read_image_round_trip(void)
{
  gchar *root_dir = g_dir_make_tmp("philatelist-storage-read-XXXXXX", NULL);
  PhilatelistConfig config;
  gchar *relative_path = NULL;
  gchar *absolute_path = NULL;
  guint8 *read_data = NULL;
  gsize read_len = 0;
  gchar *month_dir = NULL;
  gchar *year_dir = NULL;
  gchar *images_dir = NULL;
  GError *error = NULL;

  g_assert_nonnull(root_dir);
  init_storage_config(&config, root_dir);

  g_assert_true(philatelist_storage_store_image(&config,
                                                "stamp.png",
                                                png_bytes,
                                                sizeof(png_bytes),
                                                &relative_path,
                                                &error));
  g_assert_no_error(error);

  g_assert_true(philatelist_storage_read_image(&config,
                                               relative_path,
                                               &read_data,
                                               &read_len,
                                               &error));
  g_assert_no_error(error);
  g_assert_cmpuint(read_len, ==, sizeof(png_bytes));
  g_assert_cmpint(memcmp(read_data, png_bytes, sizeof(png_bytes)), ==, 0);

  absolute_path = philatelist_storage_absolute_path(&config, relative_path);
  month_dir = g_path_get_dirname(absolute_path);
  year_dir = g_path_get_dirname(month_dir);
  images_dir = g_path_get_dirname(year_dir);
  g_assert_cmpint(g_remove(absolute_path), ==, 0);
  g_assert_cmpint(g_rmdir(month_dir), ==, 0);
  g_assert_cmpint(g_rmdir(year_dir), ==, 0);
  g_assert_cmpint(g_rmdir(images_dir), ==, 0);
  g_assert_cmpint(g_rmdir(root_dir), ==, 0);

  g_free(read_data);
  g_free(relative_path);
  g_free(absolute_path);
  g_free(month_dir);
  g_free(year_dir);
  g_free(images_dir);
  clear_inline_config(&config);
  g_free(root_dir);
}

static void
test_read_image_rejects_path_traversal(void)
{
  gchar *root_dir = g_dir_make_tmp("philatelist-storage-traverse-XXXXXX", NULL);
  PhilatelistConfig config;
  guint8 *read_data = NULL;
  gsize read_len = 0;
  GError *error = NULL;

  g_assert_nonnull(root_dir);
  init_storage_config(&config, root_dir);

  g_assert_false(philatelist_storage_read_image(&config,
                                                "../../etc/passwd",
                                                &read_data,
                                                &read_len,
                                                &error));
  g_assert_error(error, PHILATELIST_STORAGE_ERROR, PHILATELIST_STORAGE_ERROR_INVALID_FILENAME);
  g_assert_null(read_data);
  g_clear_error(&error);

  clear_inline_config(&config);
  g_assert_cmpint(g_rmdir(root_dir), ==, 0);
  g_free(root_dir);
}

static void
test_storage_backend_name_is_local(void)
{
  PhilatelistConfig config;

  init_storage_config(&config, "/tmp/philatelist-storage-backend");
  g_assert_cmpstr(philatelist_storage_backend_name(&config), ==, "local");
  clear_inline_config(&config);
}

int
main(int argc, char **argv)
{
  g_test_init(&argc, &argv, NULL);

  g_test_add_func("/storage/store-png-image-under-storage-root",
                  test_store_png_image_under_storage_root);
  g_test_add_func("/storage/rejects-dangerous-filename-and-unknown-format",
                  test_rejects_dangerous_filename_and_unknown_format);
  g_test_add_func("/storage/store-jpeg-with-generated-name",
                  test_store_jpeg_with_generated_name);
  g_test_add_func("/storage/read-image-round-trip",
                  test_read_image_round_trip);
  g_test_add_func("/storage/read-image-rejects-path-traversal",
                  test_read_image_rejects_path_traversal);
  g_test_add_func("/storage/backend-name-is-local",
                  test_storage_backend_name_is_local);

  return g_test_run();
}
