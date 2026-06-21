#ifndef PHILATA_ROUTES_H
#define PHILATA_ROUTES_H

#include <glib.h>

G_BEGIN_DECLS

gboolean philata_route_is_public_http_path(const gchar *path);
gboolean philata_route_is_admin_http_path(const gchar *path);
gboolean philata_route_requires_admin_session_for_post(const gchar *method,
                                                          const gchar *path);

G_END_DECLS

#endif
