#ifndef PHILATELIST_SESSION_REPO_H
#define PHILATELIST_SESSION_REPO_H

#include <glib.h>

#include "philatelist/orm.h"

G_BEGIN_DECLS

gboolean philatelist_session_repo_lookup_admin_id(PhilatelistOrm *orm,
                                                  const gchar *username,
                                                  gint64 *admin_id,
                                                  gboolean *found,
                                                  GError **error);

gboolean philatelist_session_repo_create(PhilatelistOrm *orm,
                                         gint64 admin_user_id,
                                         const gchar *session_token,
                                         const gchar *expires_at,
                                         GError **error);

gboolean philatelist_session_repo_lookup(PhilatelistOrm *orm,
                                         const gchar *session_token,
                                         gchar **username,
                                         gchar **expires_at,
                                         GError **error);

gint philatelist_session_repo_revoke(PhilatelistOrm *orm,
                                     const gchar *session_token,
                                     GError **error);

G_END_DECLS

#endif
