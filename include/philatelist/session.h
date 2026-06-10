#ifndef PHILATELIST_SESSION_H
#define PHILATELIST_SESSION_H

#include <glib.h>

#include "philatelist/config.h"

G_BEGIN_DECLS

#define PHILATELIST_SESSION_ERROR philatelist_session_error_quark()

typedef enum {
  PHILATELIST_SESSION_ERROR_INVALID_TOKEN,
  PHILATELIST_SESSION_ERROR_DB_FAILED
} PhilatelistSessionError;

GQuark philatelist_session_error_quark(void);

gboolean philatelist_session_create_for_admin(const PhilatelistConfig *config,
                                              const gchar *username,
                                              gchar **session_token,
                                              GError **error);

gboolean philatelist_session_validate(const PhilatelistConfig *config,
                                      const gchar *session_token,
                                      gchar **username,
                                      GError **error);

gboolean philatelist_session_split_cookie_value(const gchar *cookie_value,
                                               gchar **session_token,
                                               gchar **csrf_token,
                                               GError **error);

gboolean philatelist_session_revoke(const PhilatelistConfig *config,
                                    const gchar *session_token,
                                    GError **error);

G_END_DECLS

#endif
