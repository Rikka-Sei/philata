#ifndef PHILATA_SESSION_H
#define PHILATA_SESSION_H

#include <glib.h>

#include "philata/config.h"

G_BEGIN_DECLS

#define PHILATA_SESSION_ERROR philata_session_error_quark()

typedef enum {
  PHILATA_SESSION_ERROR_INVALID_TOKEN,
  PHILATA_SESSION_ERROR_DB_FAILED
} PhilataSessionError;

GQuark philata_session_error_quark(void);

gboolean philata_session_create_for_admin(const PhilataConfig *config,
                                              const gchar *username,
                                              gchar **session_token,
                                              GError **error);

gboolean philata_session_validate(const PhilataConfig *config,
                                      const gchar *session_token,
                                      gchar **username,
                                      GError **error);

gboolean philata_session_split_cookie_value(const gchar *cookie_value,
                                               gchar **session_token,
                                               gchar **csrf_token,
                                               GError **error);

gboolean philata_session_revoke(const PhilataConfig *config,
                                    const gchar *session_token,
                                    GError **error);

G_END_DECLS

#endif
