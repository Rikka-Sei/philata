#ifndef PHILATA_STAMP_REPO_H
#define PHILATA_STAMP_REPO_H

#include <glib.h>

#include "philata/orm.h"
#include "philata/stamp.h"

G_BEGIN_DECLS

gboolean philata_stamp_repo_create(PhilataOrm *orm,
                                       gint64 collection_id,
                                       const gchar *title,
                                       const gchar *description,
                                       const gchar *image_path,
                                       gint64 *stamp_id,
                                       GError **error);

gboolean philata_stamp_repo_update_exif(PhilataOrm *orm,
                                            gint64 stamp_id,
                                            const PhilataExif *exif,
                                            GError **error);

gboolean philata_stamp_repo_update(PhilataOrm *orm,
                                       gint64 stamp_id,
                                       const gchar *title,
                                       const gchar *description,
                                       GError **error);

gboolean philata_stamp_repo_delete(PhilataOrm *orm,
                                       gint64 stamp_id,
                                       GError **error);

GPtrArray *philata_stamp_repo_list_for_collection(PhilataOrm *orm,
                                                       gint64 collection_id,
                                                       GError **error);

gboolean philata_stamp_repo_get_by_id(PhilataOrm *orm,
                                           gint64 stamp_id,
                                           gboolean require_public_collection,
                                           PhilataStamp **stamp,
                                           GError **error);

gboolean philata_stamp_repo_image_visibility(PhilataOrm *orm,
                                                  const gchar *image_path,
                                                  gboolean *found,
                                                  gboolean *is_public,
                                                  gint64 *collection_id,
                                                  GError **error);

G_END_DECLS

#endif
