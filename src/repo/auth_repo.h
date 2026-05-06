#ifndef PHILATELIST_AUTH_REPO_H
#define PHILATELIST_AUTH_REPO_H

#include <glib.h>

#include "philatelist/orm.h"

G_BEGIN_DECLS

gboolean philatelist_auth_repo_lookup_password_hash(PhilatelistOrm *orm,
                                                    const gchar *username,
                                                    gchar **password_hash,
                                                    GError **error);

GPtrArray *philatelist_auth_repo_list_admin_usernames(PhilatelistOrm *orm,
                                                      GError **error);

gboolean philatelist_auth_repo_create_admin(PhilatelistOrm *orm,
                                            const gchar *username,
                                            const gchar *password_hash,
                                            GError **error);

gint philatelist_auth_repo_set_password_hash(PhilatelistOrm *orm,
                                             const gchar *username,
                                             const gchar *password_hash,
                                             GError **error);

gint philatelist_auth_repo_delete_admin(PhilatelistOrm *orm,
                                        const gchar *username,
                                        GError **error);

G_END_DECLS

#endif
