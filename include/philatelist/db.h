#ifndef PHILATELIST_DB_H
#define PHILATELIST_DB_H

#include <glib.h>

#include "philatelist/config.h"

G_BEGIN_DECLS

#define PHILATELIST_DB_ERROR philatelist_db_error_quark()

typedef enum {
  PHILATELIST_DB_ERROR_INVALID_CONFIG,
  PHILATELIST_DB_ERROR_OPEN_FAILED,
  PHILATELIST_DB_ERROR_QUERY_FAILED
} PhilatelistDbError;

typedef struct _PhilatelistDb PhilatelistDb;

GQuark philatelist_db_error_quark(void);

gboolean philatelist_db_validate_config(const PhilatelistConfig *config,
                                        GError **error);

gchar *philatelist_db_describe_target(const PhilatelistConfig *config);

PhilatelistDb *philatelist_db_open(const PhilatelistConfig *config,
                                   GError **error);

PhilatelistDbBackend philatelist_db_backend(const PhilatelistDb *db);

void philatelist_db_close(PhilatelistDb *db);

G_END_DECLS

#endif
