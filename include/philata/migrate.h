#ifndef PHILATA_MIGRATE_H
#define PHILATA_MIGRATE_H

#include <glib.h>

#include "philata/config.h"

G_BEGIN_DECLS

#define PHILATA_MIGRATE_ERROR philata_migrate_error_quark()

typedef enum {
  PHILATA_MIGRATE_ERROR_IO,
  PHILATA_MIGRATE_ERROR_INVALID_FILENAME
} PhilataMigrateError;

typedef struct {
  guint version;
  gchar *name;
  gchar *path;
} PhilataMigration;

typedef struct {
  GPtrArray *items;
} PhilataMigrationPlan;

GQuark philata_migrate_error_quark(void);

PhilataMigrationPlan *philata_migrate_discover(const gchar *root_dir,
                                                       PhilataDbBackend backend,
                                                       GError **error);

guint philata_migration_plan_length(const PhilataMigrationPlan *plan);

const PhilataMigration *philata_migration_plan_get(const PhilataMigrationPlan *plan,
                                                           guint index_);

gboolean philata_migrate_apply_pending(const PhilataConfig *config,
                                           guint *applied_count,
                                           GError **error);

void philata_migration_plan_free(PhilataMigrationPlan *plan);

G_END_DECLS

#endif
