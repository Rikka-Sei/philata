#ifndef PHILATELIST_RENDER_H
#define PHILATELIST_RENDER_H

#include <glib.h>

#include "philatelist/config.h"

G_BEGIN_DECLS

gboolean philatelist_render_configure(const PhilatelistConfig *config,
                                      GError **error);

void philatelist_render_shutdown(void);

gchar *philatelist_render_public_homepage(void);
gchar *philatelist_render_collection_listing(void);
gchar *philatelist_render_admin_login(void);
gchar *philatelist_render_gemini_homepage(void);
gchar *philatelist_render_gemini_collection_listing(void);
gchar *philatelist_render_gemini_stamp_listing(void);

G_END_DECLS

#endif
