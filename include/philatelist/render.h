#ifndef PHILATELIST_RENDER_H
#define PHILATELIST_RENDER_H

#include <glib.h>

#include "philatelist/collection.h"
#include "philatelist/config.h"

G_BEGIN_DECLS

gboolean philatelist_render_configure(const PhilatelistConfig *config,
                                      GError **error);

void philatelist_render_shutdown(void);

gchar *philatelist_render_public_homepage(void);
gchar *philatelist_render_collection_listing(void);
gchar *philatelist_render_public_homepage_with_collections(const GPtrArray *collections);
gchar *philatelist_render_collection_listing_with_items(const GPtrArray *collections);
gchar *philatelist_render_collection_detail(const PhilatelistCollection *collection);
gchar *philatelist_render_admin_login(void);
gchar *philatelist_render_admin_dashboard(const GPtrArray *collections);
gchar *philatelist_render_admin_collection_form(const gchar *error_message,
                                                const gchar *slug,
                                                const gchar *title,
                                                const gchar *description,
                                                gboolean is_public);
gchar *philatelist_render_gemini_homepage(void);
gchar *philatelist_render_gemini_collection_listing(void);
gchar *philatelist_render_gemini_collection_listing_with_items(const GPtrArray *collections);
gchar *philatelist_render_gemini_collection_detail(const PhilatelistCollection *collection);
gchar *philatelist_render_gemini_stamp_listing(void);

G_END_DECLS

#endif
