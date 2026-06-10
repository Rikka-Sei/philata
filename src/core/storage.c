#include "philatelist/storage.h"

#include <glib/gstdio.h>

#include "log.h"
#include "philatelist/thumbnail.h"

#define THUMB_SMALL  200
#define THUMB_MEDIUM 800
#define THUMB_Q      85

static void
generate_thumbnails(const gchar *absolute_path)
{
  gchar *dot = strrchr(absolute_path, '.');
  gchar *base = g_strndup(absolute_path, dot ? (gsize)(dot - absolute_path) : strlen(absolute_path));
  gchar *ext = dot ? g_strdup(dot + 1) : g_strdup("jpg");
  gchar *small = g_strdup_printf("%s_thumb_%d.%s", base, THUMB_SMALL, ext);
  gchar *medium = g_strdup_printf("%s_thumb_%d.%s", base, THUMB_MEDIUM, ext);
  GError *error = NULL;

  if (!philatelist_thumbnail_generate(absolute_path, small, THUMB_SMALL, THUMB_Q, &error)) {
    philatelist_log_warn("thumbnail %upx failed; continuing", THUMB_SMALL);
    g_clear_error(&error);
  }
  if (!philatelist_thumbnail_generate(absolute_path, medium, THUMB_MEDIUM, THUMB_Q, &error)) {
    philatelist_log_warn("thumbnail %upx failed; continuing", THUMB_MEDIUM);
    g_clear_error(&error);
  }

  g_free(base);
  g_free(ext);
  g_free(small);
  g_free(medium);
}

static gboolean
relative_path_valid(const gchar *relative_path)
{
  gchar **parts = NULL;
  gboolean valid = TRUE;

  if (relative_path == NULL || relative_path[0] == '\0' || g_path_is_absolute(relative_path)) {
    return FALSE;
  }

  parts = g_strsplit(relative_path, "/", -1);
  for (guint i = 0; parts[i] != NULL; i++) {
    if (parts[i][0] == '\0' || g_strcmp0(parts[i], ".") == 0 || g_strcmp0(parts[i], "..") == 0) {
      valid = FALSE;
      break;
    }
  }
  g_strfreev(parts);

  return valid;
}

static gboolean
filename_valid(const gchar *filename)
{
  if (filename == NULL || filename[0] == '\0') {
    return FALSE;
  }

  if (strchr(filename, '/') != NULL || strchr(filename, '\\') != NULL) {
    return FALSE;
  }

  return strstr(filename, "..") == NULL;
}

static const gchar *
detect_extension(const guint8 *data,
                 gsize data_len)
{
  if (data_len >= 8 &&
      data[0] == 0x89 && data[1] == 0x50 && data[2] == 0x4e && data[3] == 0x47 &&
      data[4] == 0x0d && data[5] == 0x0a && data[6] == 0x1a && data[7] == 0x0a) {
    return "png";
  }

  if (data_len >= 3 &&
      data[0] == 0xff && data[1] == 0xd8 && data[2] == 0xff) {
    return "jpg";
  }

  if (data_len >= 12 &&
      memcmp(data, "RIFF", 4) == 0 &&
      memcmp(data + 8, "WEBP", 4) == 0) {
    return "webp";
  }

  return NULL;
}

static gchar *
storage_make_relative_path(const gchar *extension)
{
  GDateTime *now = g_date_time_new_now_local();
  gchar *year = g_date_time_format(now, "%Y");
  gchar *month = g_date_time_format(now, "%m");
  gchar *uuid = g_uuid_string_random();
  gchar *relative_path = g_build_filename("images", year, month, NULL);
  gchar *file_name = g_strdup_printf("%s.%s", uuid, extension);
  gchar *full_relative_path = g_build_filename(relative_path, file_name, NULL);

  g_free(year);
  g_free(month);
  g_free(uuid);
  g_free(relative_path);
  g_free(file_name);
  g_date_time_unref(now);
  return full_relative_path;
}

GQuark
philatelist_storage_error_quark(void)
{
  return g_quark_from_static_string("philatelist-storage-error");
}

/* ------------------------------------------------------------------------- *
 * Local filesystem backend
 *
 * Each backend implements the PhilatelistStorageBackend vtable below. The
 * public API at the bottom of this file never touches the filesystem directly
 * — it always goes through the backend selected for the active configuration,
 * so an object-storage backend (e.g. S3) can be added without changing any
 * caller. The local backend keeps blobs under config->storage_root_dir.
 * ------------------------------------------------------------------------- */

static gchar *
local_absolute_path(const PhilatelistConfig *config,
                    const gchar *relative_path)
{
  g_return_val_if_fail(config != NULL, NULL);
  g_return_val_if_fail(config->storage_root_dir != NULL, NULL);
  g_return_val_if_fail(relative_path_valid(relative_path), NULL);

  return g_build_filename(config->storage_root_dir, relative_path, NULL);
}

static gboolean
local_store_image(const PhilatelistConfig *config,
                  const gchar *original_filename,
                  const guint8 *data,
                  gsize data_len,
                  gchar **relative_path,
                  GError **error)
{
  const gchar *extension = NULL;
  gchar *generated_relative_path = NULL;
  gchar *absolute_path = NULL;
  gchar *parent_dir = NULL;

  g_return_val_if_fail(relative_path != NULL, FALSE);
  *relative_path = NULL;

  if (config == NULL || config->storage_root_dir == NULL || config->storage_root_dir[0] == '\0') {
    g_set_error(error,
                PHILATELIST_STORAGE_ERROR,
                PHILATELIST_STORAGE_ERROR_CONFIG,
                "storage root directory is not configured");
    return FALSE;
  }

  if (!filename_valid(original_filename)) {
    g_set_error(error,
                PHILATELIST_STORAGE_ERROR,
                PHILATELIST_STORAGE_ERROR_INVALID_FILENAME,
                "invalid original filename");
    return FALSE;
  }

  extension = detect_extension(data, data_len);
  if (extension == NULL) {
    g_set_error(error,
                PHILATELIST_STORAGE_ERROR,
                PHILATELIST_STORAGE_ERROR_UNSUPPORTED_FORMAT,
                "unsupported image format");
    return FALSE;
  }

  generated_relative_path = storage_make_relative_path(extension);
  if (!relative_path_valid(generated_relative_path)) {
    g_set_error(error,
                PHILATELIST_STORAGE_ERROR,
                PHILATELIST_STORAGE_ERROR_WRITE_FAILED,
                "failed to generate storage path");
    g_free(generated_relative_path);
    return FALSE;
  }

  absolute_path = local_absolute_path(config, generated_relative_path);
  parent_dir = g_path_get_dirname(absolute_path);
  if (g_mkdir_with_parents(parent_dir, 0755) != 0 ||
      !g_file_set_contents(absolute_path, (const gchar *) data, (gssize) data_len, NULL)) {
    g_set_error(error,
                PHILATELIST_STORAGE_ERROR,
                PHILATELIST_STORAGE_ERROR_WRITE_FAILED,
                "failed to store image");
    g_free(parent_dir);
    g_free(absolute_path);
    g_free(generated_relative_path);
    return FALSE;
  }

  g_free(parent_dir);
  g_free(absolute_path);
  *relative_path = generated_relative_path;

  {
    gchar *abs = local_absolute_path(config, generated_relative_path);
    generate_thumbnails(abs);
    g_free(abs);
  }

  return TRUE;
}

static gboolean
local_read_image(const PhilatelistConfig *config,
                 const gchar *relative_path,
                 guint8 **data,
                 gsize *data_len,
                 GError **error)
{
  gchar *absolute_path = NULL;
  gchar *contents = NULL;
  gsize length = 0;

  g_return_val_if_fail(data != NULL, FALSE);
  g_return_val_if_fail(data_len != NULL, FALSE);

  *data = NULL;
  *data_len = 0;

  if (config == NULL || config->storage_root_dir == NULL || config->storage_root_dir[0] == '\0') {
    g_set_error(error,
                PHILATELIST_STORAGE_ERROR,
                PHILATELIST_STORAGE_ERROR_CONFIG,
                "storage root directory is not configured");
    return FALSE;
  }

  /* Reuse the path validator that store/absolute_path rely on so a request
   * for "../../etc/passwd" can never escape the storage root. */
  if (!relative_path_valid(relative_path)) {
    g_set_error(error,
                PHILATELIST_STORAGE_ERROR,
                PHILATELIST_STORAGE_ERROR_INVALID_FILENAME,
                "invalid storage path");
    return FALSE;
  }

  absolute_path = g_build_filename(config->storage_root_dir, relative_path, NULL);
  if (!g_file_get_contents(absolute_path, &contents, &length, error)) {
    g_free(absolute_path);
    return FALSE;
  }

  g_free(absolute_path);
  *data = (guint8 *) contents;
  *data_len = length;
  return TRUE;
}

/* ------------------------------------------------------------------------- *
 * Backend vtable + selection
 * ------------------------------------------------------------------------- */

typedef struct {
  const char *name;
  gboolean (*store)(const PhilatelistConfig *config,
                    const gchar *original_filename,
                    const guint8 *data,
                    gsize data_len,
                    gchar **relative_path,
                    GError **error);
  gboolean (*read)(const PhilatelistConfig *config,
                   const gchar *relative_path,
                   guint8 **data,
                   gsize *data_len,
                   GError **error);
  gchar *(*absolute_path)(const PhilatelistConfig *config,
                          const gchar *relative_path);
} PhilatelistStorageBackend;

static const PhilatelistStorageBackend local_backend = {
  "local",
  local_store_image,
  local_read_image,
  local_absolute_path
};

static const PhilatelistStorageBackend *
storage_backend_for(const PhilatelistConfig *config)
{
  /* Only the local filesystem backend exists today. Object-storage backends
   * (e.g. S3) implement this same vtable and would be selected here based on
   * configuration, without touching any of the public delegators below. */
  (void) config;
  return &local_backend;
}

/* ------------------------------------------------------------------------- *
 * Public API — thin delegators over the selected backend
 * ------------------------------------------------------------------------- */

gboolean
philatelist_storage_store_image(const PhilatelistConfig *config,
                                const gchar *original_filename,
                                const guint8 *data,
                                gsize data_len,
                                gchar **relative_path,
                                GError **error)
{
  return storage_backend_for(config)->store(config, original_filename, data, data_len, relative_path, error);
}

gchar *
philatelist_storage_absolute_path(const PhilatelistConfig *config,
                                  const gchar *relative_path)
{
  return storage_backend_for(config)->absolute_path(config, relative_path);
}

gboolean
philatelist_storage_read_image(const PhilatelistConfig *config,
                               const gchar *relative_path,
                               guint8 **data,
                               gsize *data_len,
                               GError **error)
{
  return storage_backend_for(config)->read(config, relative_path, data, data_len, error);
}

const gchar *
philatelist_storage_backend_name(const PhilatelistConfig *config)
{
  return storage_backend_for(config)->name;
}
