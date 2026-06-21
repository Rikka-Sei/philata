#ifndef PHILATA_COMMENT_REPO_H
#define PHILATA_COMMENT_REPO_H

#include <glib.h>

#include "philata/comment.h"
#include "philata/orm.h"

G_BEGIN_DECLS

gboolean philata_comment_repo_create(PhilataOrm *orm,
                                         gint64 stamp_id,
                                         const gchar *author_name,
                                         const gchar *author_email,
                                         const gchar *body,
                                         const gchar *author_ip,
                                         gint64 *comment_id,
                                         GError **error);

GPtrArray *philata_comment_repo_list_by_stamp_status(PhilataOrm *orm,
                                                         gint64 stamp_id,
                                                         const gchar *status,
                                                         GError **error);

GPtrArray *philata_comment_repo_list_by_status(PhilataOrm *orm,
                                                   const gchar *status,
                                                   GError **error);

gboolean philata_comment_repo_update_status(PhilataOrm *orm,
                                                gint64 comment_id,
                                                const gchar *status,
                                                gboolean *updated,
                                                GError **error);

G_END_DECLS

#endif
