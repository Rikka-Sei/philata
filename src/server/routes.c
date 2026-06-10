#include "philatelist/routes.h"

static gboolean
path_has_non_empty_suffix(const gchar *path,
                          const gchar *prefix)
{
  const gchar *suffix = path + strlen(prefix);

  return *suffix != '\0';
}

gboolean
philatelist_route_is_public_http_path(const gchar *path)
{
  if (path == NULL) {
    return FALSE;
  }

  if (g_strcmp0(path, "/") == 0 ||
      g_strcmp0(path, "/collections") == 0 ||
      g_strcmp0(path, "/search") == 0) {
    return TRUE;
  }

  if (g_str_has_prefix(path, "/collections/")) {
    return path_has_non_empty_suffix(path, "/collections/");
  }

  if (g_str_has_prefix(path, "/stamps/")) {
    return path_has_non_empty_suffix(path, "/stamps/");
  }

  if (g_strcmp0(path, "/tags") == 0) {
    return TRUE;
  }

  if (g_str_has_prefix(path, "/tags/")) {
    return path_has_non_empty_suffix(path, "/tags/");
  }

  if (g_str_has_prefix(path, "/search/")) {
    return path_has_non_empty_suffix(path, "/search/");
  }

  return FALSE;
}

gboolean
philatelist_route_is_admin_http_path(const gchar *path)
{
  if (path == NULL) {
    return FALSE;
  }

  if (g_strcmp0(path, "/admin") == 0 || g_strcmp0(path, "/admin/login") == 0) {
    return TRUE;
  }

  return g_str_has_prefix(path, "/admin/");
}

gboolean
philatelist_route_requires_admin_session_for_post(const gchar *method,
                                                const gchar *path)
{
  if (method == NULL || path == NULL) {
    return FALSE;
  }

  return g_strcmp0(method, "POST") == 0 &&
         philatelist_route_is_admin_http_path(path) &&
         g_strcmp0(path, "/admin/login") != 0;
}
