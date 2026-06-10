#ifndef PHILATELIST_SHARE_REPO_H
#define PHILATELIST_SHARE_REPO_H

#include <glib.h>

#include "philatelist/orm.h"

G_BEGIN_DECLS

typedef struct {
  gint64 collection_id;
  gchar *password_hash;
} PhilatelistShareRepoRow;

void philatelist_share_repo_row_clear(PhilatelistShareRepoRow *row);

gboolean philatelist_share_repo_lookup(PhilatelistOrm *orm,
                                       const gchar *share_token,
                                       PhilatelistShareRepoRow *row,
                                       gboolean *found,
                                       GError **error);

gboolean philatelist_share_repo_create(PhilatelistOrm *orm,
                                       gint64 collection_id,
                                       const gchar *share_token,
                                       const gchar *password_hash,
                                       const gchar *expires_at,
                                       GError **error);

G_END_DECLS

#endif
