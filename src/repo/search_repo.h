#ifndef PHILATA_SEARCH_REPO_H
#define PHILATA_SEARCH_REPO_H

#include <glib.h>

#include "philata/collection.h"
#include "philata/orm.h"
#include "philata/stamp.h"

G_BEGIN_DECLS

GPtrArray *philata_search_repo_find_public_collections(PhilataOrm *orm,
                                                           const gchar *like_pattern,
                                                           GError **error);

GPtrArray *philata_search_repo_find_public_stamps(PhilataOrm *orm,
                                                      const gchar *like_pattern,
                                                      GError **error);

GPtrArray *philata_search_repo_find_public_stamps_by_tag(PhilataOrm *orm,
                                                             const gchar *like_pattern,
                                                             GError **error);

G_END_DECLS

#endif
