#ifndef PHILATA_COLLECTION_REPO_H
#define PHILATA_COLLECTION_REPO_H

#include <glib.h>

#include "philata/collection.h"
#include "philata/orm.h"

G_BEGIN_DECLS

gboolean philata_collection_repo_create(PhilataOrm *orm,
                                            const gchar *slug,
                                            const gchar *title,
                                            const gchar *description,
                                            gboolean is_public,
                                            gint64 *collection_id,
                                            GError **error);

gint philata_collection_repo_update(PhilataOrm *orm,
                                        gint64 id,
                                        const gchar *slug,
                                        const gchar *title,
                                        const gchar *description,
                                        gboolean is_public,
                                        GError **error);

gboolean philata_collection_repo_delete_stamps_and_tags(PhilataOrm *orm,
                                                            gint64 collection_id,
                                                            GError **error);

gint philata_collection_repo_delete_by_id(PhilataOrm *orm,
                                              gint64 collection_id,
                                              GError **error);

gboolean philata_collection_repo_record_revision(PhilataOrm *orm,
                                                     const PhilataCollection *collection,
                                                     const gchar *revision_action,
                                                     GError **error);

GPtrArray *philata_collection_repo_list_public(PhilataOrm *orm,
                                                   GError **error);

GPtrArray *philata_collection_repo_list_all(PhilataOrm *orm,
                                                GError **error);

gboolean philata_collection_repo_get_by_slug(PhilataOrm *orm,
                                                 const gchar *slug,
                                                 gboolean require_public,
                                                 PhilataCollection **collection,
                                                 GError **error);

gboolean philata_collection_repo_get_by_id(PhilataOrm *orm,
                                               gint64 collection_id,
                                               PhilataCollection **collection,
                                               GError **error);

GPtrArray *philata_collection_repo_revision_list(PhilataOrm *orm,
                                                     const gchar *slug,
                                                     GError **error);

gboolean philata_collection_repo_get_revision_by_id(PhilataOrm *orm,
                                                        gint64 revision_id,
                                                        PhilataCollectionRevision **revision,
                                                        GError **error);

G_END_DECLS

#endif
