#ifndef PHILATELIST_SHARE_H
#define PHILATELIST_SHARE_H

#include <glib.h>

#include "philatelist/config.h"

G_BEGIN_DECLS

#define PHILATELIST_SHARE_ERROR philatelist_share_error_quark()

typedef enum {
  PHILATELIST_SHARE_ERROR_INVALID_PASSWORD,
  PHILATELIST_SHARE_ERROR_INVALID_TOKEN,
  PHILATELIST_SHARE_ERROR_COLLECTION_NOT_FOUND,
  PHILATELIST_SHARE_ERROR_HASH_FAILED
} PhilatelistShareError;

GQuark philatelist_share_error_quark(void);

gboolean philatelist_share_create_collection_link(const PhilatelistConfig *config,
                                                  gint64 collection_id,
                                                  const gchar *password,
                                                  const gchar *expires_at,
                                                  gchar **share_token,
                                                  GError **error);

gboolean philatelist_share_lookup_collection_id(const PhilatelistConfig *config,
                                                const gchar *share_token,
                                                gint64 *collection_id,
                                                GError **error);

gboolean philatelist_share_authenticate_collection_link(const PhilatelistConfig *config,
                                                        const gchar *share_token,
                                                        const gchar *password,
                                                        gboolean *authenticated,
                                                        gint64 *collection_id,
                                                        GError **error);

G_END_DECLS

#endif
