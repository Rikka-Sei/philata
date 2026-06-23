#ifndef PHILATA_TAG_REPO_H
#define PHILATA_TAG_REPO_H

#include <glib.h>

#include "philata/orm.h"
#include "philata/stamp.h"
#include "philata/tag.h"

G_BEGIN_DECLS

gboolean philata_tag_repo_find_id(PhilataOrm *orm,
                                      const gchar *category,
                                      const gchar *value,
                                      gint64 *tag_id,
                                      gboolean *found,
                                      GError **error);

gboolean philata_tag_repo_create(PhilataOrm *orm,
                                     const gchar *category,
                                     const gchar *value,
                                     gint64 *tag_id,
                                     GError **error);

gboolean philata_tag_repo_stamp_has_tag(PhilataOrm *orm,
                                            gint64 stamp_id,
                                            gint64 tag_id,
                                            gboolean *attached,
                                            GError **error);

gint philata_tag_repo_attach_to_stamp(PhilataOrm *orm,
                                          gint64 stamp_id,
                                          gint64 tag_id,
                                          GError **error);

gint philata_tag_repo_detach_from_stamp(PhilataOrm *orm,
                                            gint64 stamp_id,
                                            gint64 tag_id,
                                            GError **error);

GPtrArray *philata_tag_repo_list_for_stamp(PhilataOrm *orm,
                                               gint64 stamp_id,
                                               GError **error);

GPtrArray *philata_tag_repo_list_all(PhilataOrm *orm,
                                         GError **error);

GPtrArray *philata_tag_repo_list_public_stamps(PhilataOrm *orm,
                                                   const gchar *category,
                                                   const gchar *value,
                                                   GError **error);

G_END_DECLS

#endif
