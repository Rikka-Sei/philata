#ifndef PHILATELIST_COMMENT_REPO_H
#define PHILATELIST_COMMENT_REPO_H

#include <glib.h>

#include "philatelist/comment.h"
#include "philatelist/orm.h"

G_BEGIN_DECLS

gboolean philatelist_comment_repo_create(PhilatelistOrm *orm,
                                         gint64 stamp_id,
                                         const gchar *author_name,
                                         const gchar *author_email,
                                         const gchar *body,
                                         const gchar *author_ip,
                                         gint64 *comment_id,
                                         GError **error);

GPtrArray *philatelist_comment_repo_list_by_stamp_status(PhilatelistOrm *orm,
                                                         gint64 stamp_id,
                                                         const gchar *status,
                                                         GError **error);

GPtrArray *philatelist_comment_repo_list_by_status(PhilatelistOrm *orm,
                                                   const gchar *status,
                                                   GError **error);

gboolean philatelist_comment_repo_update_status(PhilatelistOrm *orm,
                                                gint64 comment_id,
                                                const gchar *status,
                                                gboolean *updated,
                                                GError **error);

G_END_DECLS

#endif
