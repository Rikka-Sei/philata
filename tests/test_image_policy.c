#include <unistd.h>

#include <glib.h>
#include <glib/gstdio.h>

#include "philatelist/config.h"
#include "philatelist/image_policy.h"

static gchar *
write_temp_config(const gchar *contents)
{
  gchar *path = NULL;
  gint fd = g_file_open_tmp("philatelist-image-policy-XXXXXX.conf", &path, NULL);

  g_assert_cmpint(fd, >=, 0);
  g_assert_cmpint(close(fd), ==, 0);
  g_assert_true(g_file_set_contents(path, contents, -1, NULL));
  return path;
}

static void
test_parses_protocol_thumbnail_format_preferences(void)
{
  const gchar *contents =
    "server: {\n"
    "  http_listen = \"127.0.0.1\";\n"
    "  http_port = 8080;\n"
    "  gemini_listen = \"127.0.0.1\";\n"
    "  gemini_port = 1965;\n"
    "  tls_cert_file = \"/tmp/cert.pem\";\n"
    "  tls_key_file = \"/tmp/key.pem\";\n"
    "};\n"
    "database: {\n"
    "  backend = \"sqlite\";\n"
    "  sqlite_path = \"./var/philatelist.db\";\n"
    "};\n"
    "paths: {\n"
    "  migration_dir = \"./migrations\";\n"
    "  storage_root_dir = \"./var/storage\";\n"
    "};\n"
    "images: {\n"
    "  http_thumbnail_formats = (\"webp\", \"jpg\", \"png\");\n"
    "  gemini_thumbnail_formats = (\"jpg\", \"png\");\n"
    "};\n";
  gchar *path = write_temp_config(contents);
  PhilatelistConfig *config = NULL;
  GError *error = NULL;

  g_assert_true(philatelist_config_load_file(path, &config, &error));
  g_assert_no_error(error);
  g_assert_nonnull(config);
  g_assert_nonnull(config->http_thumbnail_formats);
  g_assert_nonnull(config->gemini_thumbnail_formats);
  g_assert_cmpuint(config->http_thumbnail_formats->len, ==, 3);
  g_assert_cmpuint(config->gemini_thumbnail_formats->len, ==, 2);
  g_assert_cmpint(g_array_index(config->http_thumbnail_formats, PhilatelistImageFormat, 0), ==, PHILATELIST_IMAGE_FORMAT_WEBP);
  g_assert_cmpint(g_array_index(config->http_thumbnail_formats, PhilatelistImageFormat, 1), ==, PHILATELIST_IMAGE_FORMAT_JPEG);
  g_assert_cmpint(g_array_index(config->gemini_thumbnail_formats, PhilatelistImageFormat, 0), ==, PHILATELIST_IMAGE_FORMAT_JPEG);

  philatelist_config_free(config);
  g_assert_cmpint(g_unlink(path), ==, 0);
  g_free(path);
}

static void
test_http_policy_prefers_webp_when_client_accepts_it(void)
{
  PhilatelistConfig config = { 0 };
  PhilatelistImageFormat format = PHILATELIST_IMAGE_FORMAT_JPEG;
  PhilatelistImageFormat item = PHILATELIST_IMAGE_FORMAT_WEBP;
  GError *error = NULL;

  config.http_thumbnail_formats = g_array_new(FALSE, FALSE, sizeof(PhilatelistImageFormat));
  item = PHILATELIST_IMAGE_FORMAT_WEBP;
  g_array_append_val(config.http_thumbnail_formats, item);
  item = PHILATELIST_IMAGE_FORMAT_JPEG;
  g_array_append_val(config.http_thumbnail_formats, item);
  item = PHILATELIST_IMAGE_FORMAT_PNG;
  g_array_append_val(config.http_thumbnail_formats, item);

  g_assert_true(philatelist_image_policy_select_http_format(&config,
                                                            "image/webp,image/apng,image/*,*/*;q=0.8",
                                                            &format,
                                                            &error));
  g_assert_no_error(error);
  g_assert_cmpint(format, ==, PHILATELIST_IMAGE_FORMAT_WEBP);

  g_array_unref(config.http_thumbnail_formats);
}

static void
test_http_policy_falls_back_to_jpeg_when_webp_not_accepted(void)
{
  PhilatelistConfig config = { 0 };
  PhilatelistImageFormat format = PHILATELIST_IMAGE_FORMAT_WEBP;
  PhilatelistImageFormat item = PHILATELIST_IMAGE_FORMAT_WEBP;
  GError *error = NULL;

  config.http_thumbnail_formats = g_array_new(FALSE, FALSE, sizeof(PhilatelistImageFormat));
  item = PHILATELIST_IMAGE_FORMAT_WEBP;
  g_array_append_val(config.http_thumbnail_formats, item);
  item = PHILATELIST_IMAGE_FORMAT_JPEG;
  g_array_append_val(config.http_thumbnail_formats, item);
  item = PHILATELIST_IMAGE_FORMAT_PNG;
  g_array_append_val(config.http_thumbnail_formats, item);

  g_assert_true(philatelist_image_policy_select_http_format(&config,
                                                            "image/jpeg,image/png;q=0.9,*/*;q=0.1",
                                                            &format,
                                                            &error));
  g_assert_no_error(error);
  g_assert_cmpint(format, ==, PHILATELIST_IMAGE_FORMAT_JPEG);

  g_array_unref(config.http_thumbnail_formats);
}

static void
test_gemini_policy_prefers_first_configured_format(void)
{
  PhilatelistConfig config = { 0 };
  PhilatelistImageFormat format = PHILATELIST_IMAGE_FORMAT_WEBP;
  PhilatelistImageFormat item = PHILATELIST_IMAGE_FORMAT_JPEG;
  GError *error = NULL;

  config.gemini_thumbnail_formats = g_array_new(FALSE, FALSE, sizeof(PhilatelistImageFormat));
  item = PHILATELIST_IMAGE_FORMAT_JPEG;
  g_array_append_val(config.gemini_thumbnail_formats, item);
  item = PHILATELIST_IMAGE_FORMAT_PNG;
  g_array_append_val(config.gemini_thumbnail_formats, item);

  g_assert_true(philatelist_image_policy_select_gemini_format(&config, &format, &error));
  g_assert_no_error(error);
  g_assert_cmpint(format, ==, PHILATELIST_IMAGE_FORMAT_JPEG);

  g_array_unref(config.gemini_thumbnail_formats);
}

int
main(int argc, char **argv)
{
  g_test_init(&argc, &argv, NULL);

  g_test_add_func("/image-policy/config/parses-protocol-thumbnail-format-preferences",
                  test_parses_protocol_thumbnail_format_preferences);
  g_test_add_func("/image-policy/http/prefers-webp-when-client-accepts-it",
                  test_http_policy_prefers_webp_when_client_accepts_it);
  g_test_add_func("/image-policy/http/falls-back-to-jpeg-when-webp-not-accepted",
                  test_http_policy_falls_back_to_jpeg_when_webp_not_accepted);
  g_test_add_func("/image-policy/gemini/prefers-first-configured-format",
                  test_gemini_policy_prefers_first_configured_format);

  return g_test_run();
}
