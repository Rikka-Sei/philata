#ifndef PHILATELIST_RENDER_H
#define PHILATELIST_RENDER_H

#include <glib.h>

G_BEGIN_DECLS

gchar *philatelist_render_escape_html(const gchar *raw);
gchar *philatelist_render_public_homepage(void);
gchar *philatelist_render_collection_listing(void);
gchar *philatelist_render_admin_login(void);

G_END_DECLS

#endif
