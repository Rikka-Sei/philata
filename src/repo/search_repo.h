#ifndef PHILATELIST_SEARCH_REPO_H
#define PHILATELIST_SEARCH_REPO_H

#include <glib.h>

#include "philatelist/collection.h"
#include "philatelist/orm.h"
#include "philatelist/stamp.h"

G_BEGIN_DECLS

GPtrArray *philatelist_search_repo_find_public_collections(PhilatelistOrm *orm,
                                                           const gchar *like_pattern,
                                                           GError **error);

GPtrArray *philatelist_search_repo_find_public_stamps(PhilatelistOrm *orm,
                                                      const gchar *like_pattern,
                                                      GError **error);

GPtrArray *philatelist_search_repo_find_public_stamps_by_tag(PhilatelistOrm *orm,
                                                             const gchar *like_pattern,
                                                             GError **error);

G_END_DECLS

#endif
