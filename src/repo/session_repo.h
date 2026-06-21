#ifndef PHILATA_SESSION_REPO_H
#define PHILATA_SESSION_REPO_H

#include <glib.h>

#include "philata/orm.h"

G_BEGIN_DECLS

gboolean philata_session_repo_lookup_admin_id(PhilataOrm *orm,
                                                  const gchar *username,
                                                  gint64 *admin_id,
                                                  gboolean *found,
                                                  GError **error);

gboolean philata_session_repo_create(PhilataOrm *orm,
                                         gint64 admin_user_id,
                                         const gchar *session_token,
                                         const gchar *expires_at,
                                         GError **error);

gboolean philata_session_repo_lookup(PhilataOrm *orm,
                                         const gchar *session_token,
                                         gchar **username,
                                         gchar **expires_at,
                                         GError **error);

gint philata_session_repo_revoke(PhilataOrm *orm,
                                     const gchar *session_token,
                                     GError **error);

G_END_DECLS

#endif
