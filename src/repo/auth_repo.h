#ifndef PHILATA_AUTH_REPO_H
#define PHILATA_AUTH_REPO_H

#include <glib.h>

#include "philata/orm.h"

G_BEGIN_DECLS

gboolean philata_auth_repo_lookup_password_hash(PhilataOrm *orm,
                                                    const gchar *username,
                                                    gchar **password_hash,
                                                    GError **error);

GPtrArray *philata_auth_repo_list_admin_usernames(PhilataOrm *orm,
                                                      GError **error);

gboolean philata_auth_repo_create_admin(PhilataOrm *orm,
                                            const gchar *username,
                                            const gchar *password_hash,
                                            GError **error);

gint philata_auth_repo_set_password_hash(PhilataOrm *orm,
                                             const gchar *username,
                                             const gchar *password_hash,
                                             GError **error);

gint philata_auth_repo_delete_admin(PhilataOrm *orm,
                                        const gchar *username,
                                        GError **error);

G_END_DECLS

#endif
