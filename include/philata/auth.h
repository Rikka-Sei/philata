#ifndef PHILATA_AUTH_H
#define PHILATA_AUTH_H

#include <glib.h>

#include "philata/config.h"

G_BEGIN_DECLS

#define PHILATA_AUTH_ERROR philata_auth_error_quark()

typedef enum {
  PHILATA_AUTH_ERROR_INVALID_USERNAME,
  PHILATA_AUTH_ERROR_INVALID_PASSWORD,
  PHILATA_AUTH_ERROR_HASH_FAILED,
  PHILATA_AUTH_ERROR_ALREADY_EXISTS
} PhilataAuthError;

GQuark philata_auth_error_quark(void);

gboolean philata_auth_hash_password(const gchar *password,
                                        gchar **password_hash,
                                        GError **error);

gboolean philata_auth_verify_password(const gchar *password,
                                          const gchar *password_hash);

gboolean philata_auth_create_admin(const PhilataConfig *config,
                                       const gchar *username,
                                       const gchar *password,
                                       GError **error);

GPtrArray *philata_auth_list_admin_usernames(const PhilataConfig *config,
                                                 GError **error);

gboolean philata_auth_set_admin_password(const PhilataConfig *config,
                                             const gchar *username,
                                             const gchar *password,
                                             gboolean *updated,
                                             GError **error);

gboolean philata_auth_delete_admin(const PhilataConfig *config,
                                       const gchar *username,
                                       gboolean *deleted,
                                       GError **error);

gboolean philata_auth_authenticate_admin(const PhilataConfig *config,
                                             const gchar *username,
                                             const gchar *password,
                                             gboolean *authenticated,
                                             GError **error);

G_END_DECLS

#endif
