#ifndef PHILATA_SHARE_H
#define PHILATA_SHARE_H

#include <glib.h>

#include "philata/config.h"

G_BEGIN_DECLS

#define PHILATA_SHARE_ERROR philata_share_error_quark()

typedef enum {
  PHILATA_SHARE_ERROR_INVALID_PASSWORD,
  PHILATA_SHARE_ERROR_INVALID_TOKEN,
  PHILATA_SHARE_ERROR_COLLECTION_NOT_FOUND,
  PHILATA_SHARE_ERROR_HASH_FAILED
} PhilataShareError;

GQuark philata_share_error_quark(void);

gboolean philata_share_create_collection_link(const PhilataConfig *config,
                                                  gint64 collection_id,
                                                  const gchar *password,
                                                  const gchar *expires_at,
                                                  gchar **share_token,
                                                  GError **error);

gboolean philata_share_lookup_collection_id(const PhilataConfig *config,
                                                const gchar *share_token,
                                                gint64 *collection_id,
                                                GError **error);

gboolean philata_share_authenticate_collection_link(const PhilataConfig *config,
                                                        const gchar *share_token,
                                                        const gchar *password,
                                                        gboolean *authenticated,
                                                        gint64 *collection_id,
                                                        GError **error);

G_END_DECLS

#endif
