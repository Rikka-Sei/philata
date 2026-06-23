#ifndef PHILATA_SHARE_REPO_H
#define PHILATA_SHARE_REPO_H

#include <glib.h>

#include "philata/orm.h"
#include "philata/share.h"

G_BEGIN_DECLS

typedef struct {
  gint64 collection_id;
  gchar *password_hash;
} PhilataShareRepoRow;

void philata_share_repo_row_clear(PhilataShareRepoRow *row);

gboolean philata_share_repo_lookup(PhilataOrm *orm,
                                       const gchar *share_token,
                                       PhilataShareRepoRow *row,
                                       gboolean *found,
                                       GError **error);

gboolean philata_share_repo_create(PhilataOrm *orm,
                                       gint64 collection_id,
                                       const gchar *share_token,
                                       const gchar *password_hash,
                                       const gchar *expires_at,
                                       GError **error);

gboolean philata_share_repo_list_for_collection(PhilataOrm *orm,
                                                    gint64 collection_id,
                                                    GPtrArray **links,
                                                    GError **error);

gboolean philata_share_repo_revoke(PhilataOrm *orm,
                                       const gchar *share_token,
                                       GError **error);

G_END_DECLS

#endif
