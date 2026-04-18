#ifndef PHILATELIST_AUTH_H
#define PHILATELIST_AUTH_H

#include <glib.h>

#include "philatelist/config.h"

G_BEGIN_DECLS

#define PHILATELIST_AUTH_ERROR philatelist_auth_error_quark()

typedef enum {
  PHILATELIST_AUTH_ERROR_INVALID_USERNAME,
  PHILATELIST_AUTH_ERROR_INVALID_PASSWORD,
  PHILATELIST_AUTH_ERROR_HASH_FAILED,
  PHILATELIST_AUTH_ERROR_ALREADY_EXISTS
} PhilatelistAuthError;

GQuark philatelist_auth_error_quark(void);

gboolean philatelist_auth_hash_password(const gchar *password,
                                        gchar **password_hash,
                                        GError **error);

gboolean philatelist_auth_verify_password(const gchar *password,
                                          const gchar *password_hash);

gboolean philatelist_auth_create_admin(const PhilatelistConfig *config,
                                       const gchar *username,
                                       const gchar *password,
                                       GError **error);

GPtrArray *philatelist_auth_list_admin_usernames(const PhilatelistConfig *config,
                                                 GError **error);

gboolean philatelist_auth_set_admin_password(const PhilatelistConfig *config,
                                             const gchar *username,
                                             const gchar *password,
                                             gboolean *updated,
                                             GError **error);

gboolean philatelist_auth_delete_admin(const PhilatelistConfig *config,
                                       const gchar *username,
                                       gboolean *deleted,
                                       GError **error);

gboolean philatelist_auth_authenticate_admin(const PhilatelistConfig *config,
                                             const gchar *username,
                                             const gchar *password,
                                             gboolean *authenticated,
                                             GError **error);

G_END_DECLS

#endif
