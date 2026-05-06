#ifndef PHILATELIST_COLLECTION_REPO_H
#define PHILATELIST_COLLECTION_REPO_H

#include <glib.h>

#include "philatelist/collection.h"
#include "philatelist/orm.h"

G_BEGIN_DECLS

gboolean philatelist_collection_repo_create(PhilatelistOrm *orm,
                                            const gchar *slug,
                                            const gchar *title,
                                            const gchar *description,
                                            gboolean is_public,
                                            gint64 *collection_id,
                                            GError **error);

gint philatelist_collection_repo_update(PhilatelistOrm *orm,
                                        gint64 id,
                                        const gchar *slug,
                                        const gchar *title,
                                        const gchar *description,
                                        gboolean is_public,
                                        GError **error);

gboolean philatelist_collection_repo_delete_stamps_and_tags(PhilatelistOrm *orm,
                                                            gint64 collection_id,
                                                            GError **error);

gint philatelist_collection_repo_delete_by_id(PhilatelistOrm *orm,
                                              gint64 collection_id,
                                              GError **error);

gboolean philatelist_collection_repo_record_revision(PhilatelistOrm *orm,
                                                     const PhilatelistCollection *collection,
                                                     const gchar *revision_action,
                                                     GError **error);

GPtrArray *philatelist_collection_repo_list_public(PhilatelistOrm *orm,
                                                   GError **error);

GPtrArray *philatelist_collection_repo_list_all(PhilatelistOrm *orm,
                                                GError **error);

gboolean philatelist_collection_repo_get_by_slug(PhilatelistOrm *orm,
                                                 const gchar *slug,
                                                 gboolean require_public,
                                                 PhilatelistCollection **collection,
                                                 GError **error);

gboolean philatelist_collection_repo_get_by_id(PhilatelistOrm *orm,
                                               gint64 collection_id,
                                               PhilatelistCollection **collection,
                                               GError **error);

GPtrArray *philatelist_collection_repo_revision_list(PhilatelistOrm *orm,
                                                     const gchar *slug,
                                                     GError **error);

gboolean philatelist_collection_repo_get_revision_by_id(PhilatelistOrm *orm,
                                                        gint64 revision_id,
                                                        PhilatelistCollectionRevision **revision,
                                                        GError **error);

G_END_DECLS

#endif
