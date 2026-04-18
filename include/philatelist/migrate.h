#ifndef PHILATELIST_MIGRATE_H
#define PHILATELIST_MIGRATE_H

#include <glib.h>

#include "philatelist/config.h"

G_BEGIN_DECLS

#define PHILATELIST_MIGRATE_ERROR philatelist_migrate_error_quark()

typedef enum {
  PHILATELIST_MIGRATE_ERROR_IO,
  PHILATELIST_MIGRATE_ERROR_INVALID_FILENAME
} PhilatelistMigrateError;

typedef struct {
  guint version;
  gchar *name;
  gchar *path;
} PhilatelistMigration;

typedef struct {
  GPtrArray *items;
} PhilatelistMigrationPlan;

GQuark philatelist_migrate_error_quark(void);

PhilatelistMigrationPlan *philatelist_migrate_discover(const gchar *root_dir,
                                                       PhilatelistDbBackend backend,
                                                       GError **error);

guint philatelist_migration_plan_length(const PhilatelistMigrationPlan *plan);

const PhilatelistMigration *philatelist_migration_plan_get(const PhilatelistMigrationPlan *plan,
                                                           guint index_);

gboolean philatelist_migrate_apply_pending(const PhilatelistConfig *config,
                                           guint *applied_count,
                                           GError **error);

void philatelist_migration_plan_free(PhilatelistMigrationPlan *plan);

G_END_DECLS

#endif
