#include <glib.h>
#include <glib/gstdio.h>

#include "philatelist/thumbnail.h"

#include <MagickWand/MagickWand.h>

static void
setup_test_image(const gchar *path)
{
  MagickWand *wand = NewMagickWand();
  g_assert_nonnull(wand);
  g_assert_cmpint(MagickSetSize(wand, 4, 3), ==, MagickTrue);
  g_assert_cmpint(MagickReadImage(wand, "xc:blue"), ==, MagickTrue);
  MagickSetImageCompressionQuality(wand, 90);
  g_assert_cmpint(MagickSetImageFormat(wand, "JPEG"), ==, MagickTrue);
  g_assert_cmpint(MagickWriteImage(wand, path), ==, MagickTrue);
  DestroyMagickWand(wand);
}

static void
test_thumbnail_init_shutdown(void)
{
  GError *error = NULL;
  g_assert_true(philatelist_thumbnail_init(&error));
  g_assert_no_error(error);
  philatelist_thumbnail_shutdown();
}

static void
test_thumbnail_generate_jpeg(void)
{
  gchar *tmp_dir = g_dir_make_tmp("philatelist-thumb-XXXXXX", NULL);
  gchar *input_path = g_build_filename(tmp_dir, "input.jpg", NULL);
  gchar *output_path = g_build_filename(tmp_dir, "output_thumb_200.jpg", NULL);
  GError *error = NULL;

  g_assert_nonnull(tmp_dir);
  g_assert_true(philatelist_thumbnail_init(&error));
  g_assert_no_error(error);
  setup_test_image(input_path);
  g_assert_true(g_file_test(input_path, G_FILE_TEST_EXISTS));

  g_assert_true(philatelist_thumbnail_generate(input_path, output_path,
                                                200, 85, &error));
  g_assert_no_error(error);
  g_assert_true(g_file_test(output_path, G_FILE_TEST_EXISTS));

  philatelist_thumbnail_shutdown();

  g_remove(input_path);
  g_remove(output_path);
  g_rmdir(tmp_dir);
  g_free(input_path);
  g_free(output_path);
  g_free(tmp_dir);
}

static void
test_thumbnail_rejects_missing_input(void)
{
  GError *error = NULL;
  g_assert_true(philatelist_thumbnail_init(&error));
  g_assert_no_error(error);

  g_assert_false(philatelist_thumbnail_generate("/nonexistent/input.jpg",
                                                 "/tmp/output.jpg",
                                                 200, 85, &error));
  g_assert_error(error, PHILATELIST_THUMBNAIL_ERROR,
                 PHILATELIST_THUMBNAIL_ERROR_OPEN_FAILED);
  g_clear_error(&error);

  philatelist_thumbnail_shutdown();
}

int
main(int argc, char **argv)
{
  g_test_init(&argc, &argv, NULL);

  g_test_add_func("/thumbnail/init-shutdown",
                  test_thumbnail_init_shutdown);
  g_test_add_func("/thumbnail/generate-jpeg",
                  test_thumbnail_generate_jpeg);
  g_test_add_func("/thumbnail/rejects-missing-input",
                  test_thumbnail_rejects_missing_input);

  return g_test_run();
}
