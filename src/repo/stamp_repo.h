#ifndef PHILATELIST_STAMP_REPO_H
#define PHILATELIST_STAMP_REPO_H

#include <glib.h>

#include "philatelist/orm.h"
#include "philatelist/stamp.h"

G_BEGIN_DECLS

gboolean philatelist_stamp_repo_create(PhilatelistOrm *orm,
                                       gint64 collection_id,
                                       const gchar *title,
                                       const gchar *description,
                                       const gchar *image_path,
                                       gint64 *stamp_id,
                                       GError **error);

gboolean philatelist_stamp_repo_update_exif(PhilatelistOrm *orm,
                                            gint64 stamp_id,
                                            const PhilatelistExif *exif,
                                            GError **error);

GPtrArray *philatelist_stamp_repo_list_for_collection(PhilatelistOrm *orm,
                                                       gint64 collection_id,
                                                       GError **error);

gboolean philatelist_stamp_repo_get_by_id(PhilatelistOrm *orm,
                                           gint64 stamp_id,
                                           gboolean require_public_collection,
                                           PhilatelistStamp **stamp,
                                           GError **error);

gboolean philatelist_stamp_repo_image_visibility(PhilatelistOrm *orm,
                                                  const gchar *image_path,
                                                  gboolean *found,
                                                  gboolean *is_public,
                                                  gint64 *collection_id,
                                                  GError **error);

G_END_DECLS

#endif
