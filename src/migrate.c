#include "philatelist/migrate.h"

#include "philatelist/orm.h"

#include <errno.h>

static gboolean
execute_sql(PhilatelistOrm *orm,
            const gchar *sql,
            GError **error)
{
  /* 迁移文件经常包含多条 DDL。
   * 单次 non-select 命令在部分 provider 下只会执行第一条，所以这里统一走 batch。 */
  return philatelist_orm_execute_batch_sql(orm, sql, error);
}

static gboolean
begin_transaction(PhilatelistOrm *orm,
                  GError **error)
{
  return philatelist_orm_begin(orm, error);
}

static gboolean
commit_transaction(PhilatelistOrm *orm,
                   GError **error)
{
  return philatelist_orm_commit(orm, error);
}

static void
rollback_transaction(PhilatelistOrm *orm)
{
  philatelist_orm_rollback(orm);
}

static gboolean
migration_table_exists(PhilatelistOrm *orm,
                       PhilatelistDbBackend backend,
                       gboolean *exists,
                       GError **error)
{
  GdaDataModel *model = NULL;
  const gchar *sql = NULL;

  g_return_val_if_fail(exists != NULL, FALSE);

  *exists = FALSE;

  switch (backend) {
    case PHILATELIST_DB_BACKEND_SQLITE:
      sql = "SELECT 1 FROM sqlite_master WHERE type='table' AND name='schema_migrations' LIMIT 1";
      break;
    case PHILATELIST_DB_BACKEND_MARIADB:
      sql = "SELECT 1 FROM information_schema.tables "
            "WHERE table_schema = DATABASE() AND table_name = 'schema_migrations' LIMIT 1";
      break;
    default:
      return FALSE;
  }

  model = philatelist_orm_execute_select(orm, sql, error);
  if (model == NULL) {
    return FALSE;
  }

  *exists = gda_data_model_get_n_rows(model) > 0;
  g_object_unref(model);
  return TRUE;
}

static gboolean
migration_is_applied(PhilatelistOrm *orm,
                     guint version,
                     gboolean *applied,
                     GError **error)
{
  GdaStatement *stmt = NULL;
  GdaSet *params = NULL;
  GdaDataModel *model = NULL;

  g_return_val_if_fail(applied != NULL, FALSE);

  *applied = FALSE;

  stmt = philatelist_orm_parse_statement(orm,
                                         "SELECT 1 FROM schema_migrations WHERE version = ##version::gint LIMIT 1",
                                         &params,
                                         error);
  if (stmt == NULL) {
    return FALSE;
  }

  if (!gda_set_set_holder_value(params, error, "version", (gint) version, NULL)) {
    g_object_unref(params);
    g_object_unref(stmt);
    return FALSE;
  }

  model = philatelist_orm_statement_execute_select(orm, stmt, params, error);
  g_object_unref(params);
  g_object_unref(stmt);
  if (model == NULL) {
    return FALSE;
  }

  *applied = gda_data_model_get_n_rows(model) > 0;
  g_object_unref(model);
  return TRUE;
}

static gboolean
record_migration(PhilatelistOrm *orm,
                 const PhilatelistMigration *migration,
                 GError **error)
{
  GdaStatement *stmt = NULL;
  GdaSet *params = NULL;
  GDateTime *now = NULL;
  gchar *applied_at = NULL;

  stmt = philatelist_orm_parse_statement(orm,
                                         "INSERT INTO schema_migrations(version, name, applied_at) "
                                         "VALUES (##version::gint, ##name::gchararray, ##applied_at::gchararray)",
                                         &params,
                                         error);
  if (stmt == NULL) {
    return FALSE;
  }

  now = g_date_time_new_now_utc();
  applied_at = g_date_time_format(now, "%Y-%m-%dT%H:%M:%SZ");
  if (!gda_set_set_holder_value(params, error, "version", (gint) migration->version, NULL) ||
      !gda_set_set_holder_value(params, error, "name", migration->name, NULL) ||
      !gda_set_set_holder_value(params, error, "applied_at", applied_at, NULL)) {
    g_date_time_unref(now);
    g_free(applied_at);
    g_object_unref(params);
    g_object_unref(stmt);
    return FALSE;
  }

  if (!philatelist_orm_non_select_succeeded(
        philatelist_orm_statement_execute_non_select(orm, stmt, params, error))) {
    g_date_time_unref(now);
    g_free(applied_at);
    g_object_unref(params);
    g_object_unref(stmt);
    return FALSE;
  }

  g_date_time_unref(now);
  g_free(applied_at);
  g_object_unref(params);
  g_object_unref(stmt);
  return TRUE;
}

static void
migration_free(PhilatelistMigration *migration)
{
  if (migration == NULL) {
    return;
  }

  g_free(migration->name);
  g_free(migration->path);
  g_free(migration);
}

static const gchar *
backend_directory_name(PhilatelistDbBackend backend)
{
  switch (backend) {
    case PHILATELIST_DB_BACKEND_SQLITE:
      return "sqlite";
    case PHILATELIST_DB_BACKEND_MARIADB:
      return "mariadb";
    default:
      return NULL;
  }
}

static gboolean
parse_migration_filename(const gchar *filename,
                         guint *version,
                         gchar **name,
                         GError **error)
{
  const gchar *underscore = NULL;
  const gchar *suffix = NULL;
  gchar *number = NULL;

  if (!g_str_has_suffix(filename, ".sql")) {
    g_set_error(error,
                PHILATELIST_MIGRATE_ERROR,
                PHILATELIST_MIGRATE_ERROR_INVALID_FILENAME,
                "invalid migration filename: %s",
                filename);
    return FALSE;
  }

  underscore = strchr(filename, '_');
  suffix = strrchr(filename, '.');
  if (underscore == NULL || suffix == NULL || underscore == filename || underscore + 1 == suffix) {
    g_set_error(error,
                PHILATELIST_MIGRATE_ERROR,
                PHILATELIST_MIGRATE_ERROR_INVALID_FILENAME,
                "invalid migration filename: %s",
                filename);
    return FALSE;
  }

  for (const gchar *cursor = filename; cursor < underscore; cursor++) {
    if (!g_ascii_isdigit(*cursor)) {
      g_set_error(error,
                  PHILATELIST_MIGRATE_ERROR,
                  PHILATELIST_MIGRATE_ERROR_INVALID_FILENAME,
                  "invalid migration filename: %s",
                  filename);
      return FALSE;
    }
  }

  number = g_strndup(filename, underscore - filename);
  *version = (guint) g_ascii_strtoull(number, NULL, 10);
  g_free(number);

  *name = g_strndup(underscore + 1, suffix - underscore - 1);
  return TRUE;
}

static gint
compare_migrations(gconstpointer left,
                   gconstpointer right)
{
  const PhilatelistMigration *a = *((PhilatelistMigration * const *) left);
  const PhilatelistMigration *b = *((PhilatelistMigration * const *) right);

  if (a->version < b->version) {
    return -1;
  }

  if (a->version > b->version) {
    return 1;
  }

  return g_strcmp0(a->name, b->name);
}

GQuark
philatelist_migrate_error_quark(void)
{
  return g_quark_from_static_string("philatelist-migrate-error");
}

PhilatelistMigrationPlan *
philatelist_migrate_discover(const gchar *root_dir,
                             PhilatelistDbBackend backend,
                             GError **error)
{
  const gchar *backend_dirname = backend_directory_name(backend);
  gchar *backend_path = NULL;
  GDir *dir = NULL;
  const gchar *entry = NULL;
  PhilatelistMigrationPlan *plan = NULL;

  if (root_dir == NULL || backend_dirname == NULL) {
    return NULL;
  }

  backend_path = g_build_filename(root_dir, backend_dirname, NULL);
  dir = g_dir_open(backend_path, 0, NULL);
  if (dir == NULL) {
    g_set_error(error,
                PHILATELIST_MIGRATE_ERROR,
                PHILATELIST_MIGRATE_ERROR_IO,
                "failed to open migration directory: %s",
                backend_path);
    g_free(backend_path);
    return NULL;
  }

  plan = g_new0(PhilatelistMigrationPlan, 1);
  plan->items = g_ptr_array_new_with_free_func((GDestroyNotify) migration_free);

  while ((entry = g_dir_read_name(dir)) != NULL) {
    PhilatelistMigration *migration = NULL;
    gchar *full_path = NULL;

    full_path = g_build_filename(backend_path, entry, NULL);
    if (!g_file_test(full_path, G_FILE_TEST_IS_REGULAR)) {
      g_free(full_path);
      continue;
    }

    migration = g_new0(PhilatelistMigration, 1);
    if (!parse_migration_filename(entry, &migration->version, &migration->name, error)) {
      g_free(full_path);
      migration_free(migration);
      g_dir_close(dir);
      g_free(backend_path);
      philatelist_migration_plan_free(plan);
      return NULL;
    }

    migration->path = full_path;
    g_ptr_array_add(plan->items, migration);
  }

  g_dir_close(dir);
  g_free(backend_path);
  g_ptr_array_sort(plan->items, compare_migrations);

  return plan;
}

guint
philatelist_migration_plan_length(const PhilatelistMigrationPlan *plan)
{
  return plan != NULL && plan->items != NULL ? plan->items->len : 0;
}

const PhilatelistMigration *
philatelist_migration_plan_get(const PhilatelistMigrationPlan *plan,
                               guint index_)
{
  g_return_val_if_fail(plan != NULL, NULL);
  g_return_val_if_fail(plan->items != NULL, NULL);
  g_return_val_if_fail(index_ < plan->items->len, NULL);

  return g_ptr_array_index(plan->items, index_);
}

gboolean
philatelist_migrate_apply_pending(const PhilatelistConfig *config,
                                  guint *applied_count,
                                  GError **error)
{
  PhilatelistMigrationPlan *plan = NULL;
  PhilatelistOrm *orm = NULL;
  gboolean table_exists = FALSE;
  guint count = 0;

  g_return_val_if_fail(config != NULL, FALSE);

  if (applied_count != NULL) {
    *applied_count = 0;
  }

  orm = philatelist_orm_open(config, error);
  if (orm == NULL) {
    return FALSE;
  }

  plan = philatelist_migrate_discover(config->migration_dir, config->db_backend, error);
  if (plan == NULL) {
    philatelist_orm_close(orm);
    return FALSE;
  }

  if (!migration_table_exists(orm, config->db_backend, &table_exists, error)) {
    if (error != NULL && *error != NULL) {
      g_printerr("migrate: failed to inspect migration table: %s\n", (*error)->message);
    }
    philatelist_migration_plan_free(plan);
    philatelist_orm_close(orm);
    return FALSE;
  }

  for (guint i = 0; i < philatelist_migration_plan_length(plan); i++) {
    const PhilatelistMigration *migration = philatelist_migration_plan_get(plan, i);
    gboolean applied = FALSE;
    gchar *sql = NULL;
    gboolean began = FALSE;
    gboolean executed = FALSE;
    gboolean recorded = FALSE;
    gboolean committed = FALSE;

    if (table_exists && !migration_is_applied(orm, migration->version, &applied, error)) {
      if (error != NULL && *error != NULL) {
        g_printerr("migrate: failed to inspect version %u: %s\n", migration->version, (*error)->message);
      }
      philatelist_migration_plan_free(plan);
      philatelist_orm_close(orm);
      return FALSE;
    }

    if (applied) {
      continue;
    }

    if (!g_file_get_contents(migration->path, &sql, NULL, error)) {
      if (error != NULL && *error != NULL) {
        g_printerr("migrate: failed to read %s: %s\n", migration->path, (*error)->message);
      }
      philatelist_migration_plan_free(plan);
      philatelist_orm_close(orm);
      return FALSE;
    }

    began = begin_transaction(orm, error);
    if (began) {
      executed = execute_sql(orm, sql, error);
    }
    if (executed) {
      recorded = record_migration(orm, migration, error);
    }
    if (recorded) {
      committed = commit_transaction(orm, error);
    }

    if (!began || !executed || !recorded || !committed) {
      if (error != NULL && *error != NULL) {
        g_printerr("migrate: failed applying %u_%s: %s\n",
                   migration->version,
                   migration->name,
                   (*error)->message);
      } else {
        g_printerr("migrate: failed applying %u_%s: began=%d executed=%d recorded=%d committed=%d\n",
                   migration->version,
                   migration->name,
                   began,
                   executed,
                   recorded,
                   committed);
      }
      rollback_transaction(orm);
      g_free(sql);
      philatelist_migration_plan_free(plan);
      philatelist_orm_close(orm);
      return FALSE;
    }

    g_free(sql);
    table_exists = TRUE;
    count++;
  }

  philatelist_migration_plan_free(plan);
  philatelist_orm_close(orm);

  if (applied_count != NULL) {
    *applied_count = count;
  }

  return TRUE;
}

void
philatelist_migration_plan_free(PhilatelistMigrationPlan *plan)
{
  if (plan == NULL) {
    return;
  }

  g_clear_pointer(&plan->items, g_ptr_array_unref);
  g_free(plan);
}
