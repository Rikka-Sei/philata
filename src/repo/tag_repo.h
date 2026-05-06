#ifndef PHILATELIST_TAG_REPO_H
#define PHILATELIST_TAG_REPO_H

#include <glib.h>

#include "philatelist/orm.h"
#include "philatelist/stamp.h"
#include "philatelist/tag.h"

G_BEGIN_DECLS

gboolean philatelist_tag_repo_find_id(PhilatelistOrm *orm,
                                      const gchar *category,
                                      const gchar *value,
                                      gint64 *tag_id,
                                      gboolean *found,
                                      GError **error);

gboolean philatelist_tag_repo_create(PhilatelistOrm *orm,
                                     const gchar *category,
                                     const gchar *value,
                                     gint64 *tag_id,
                                     GError **error);

gboolean philatelist_tag_repo_stamp_has_tag(PhilatelistOrm *orm,
                                            gint64 stamp_id,
                                            gint64 tag_id,
                                            gboolean *attached,
                                            GError **error);

gint philatelist_tag_repo_attach_to_stamp(PhilatelistOrm *orm,
                                          gint64 stamp_id,
                                          gint64 tag_id,
                                          GError **error);

GPtrArray *philatelist_tag_repo_list_for_stamp(PhilatelistOrm *orm,
                                               gint64 stamp_id,
                                               GError **error);

GPtrArray *philatelist_tag_repo_list_all(PhilatelistOrm *orm,
                                         GError **error);

GPtrArray *philatelist_tag_repo_list_public_stamps(PhilatelistOrm *orm,
                                                   const gchar *category,
                                                   const gchar *value,
                                                   GError **error);

G_END_DECLS

#endif
