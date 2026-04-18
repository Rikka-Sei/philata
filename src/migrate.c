#include "philatelist/migrate.h"

#include "db_internal.h"

#include <errno.h>

static gboolean
sqlite_exec(sqlite3 *db,
            const gchar *sql,
            GError **error)
{
  char *errmsg = NULL;

  if (sqlite3_exec(db, sql, NULL, NULL, &errmsg) != SQLITE_OK) {
    g_set_error(error,
                PHILATELIST_MIGRATE_ERROR,
                PHILATELIST_MIGRATE_ERROR_IO,
                "sqlite migration execution failed: %s",
                errmsg != NULL ? errmsg : "unknown error");
    sqlite3_free(errmsg);
    return FALSE;
  }

  return TRUE;
}

static gboolean
mariadb_drain_results(MYSQL *db,
                      GError **error)
{
  MYSQL_RES *result = mysql_store_result(db);
  if (result != NULL) {
    mysql_free_result(result);
  }

  while (mysql_more_results(db)) {
    int rc = mysql_next_result(db);
    if (rc > 0) {
      g_set_error(error,
                  PHILATELIST_MIGRATE_ERROR,
                  PHILATELIST_MIGRATE_ERROR_IO,
                  "mariadb result drain failed: %s",
                  mysql_error(db));
      return FALSE;
    }

    result = mysql_store_result(db);
    if (result != NULL) {
      mysql_free_result(result);
    }
  }

  return TRUE;
}

static gboolean
mariadb_exec(MYSQL *db,
             const gchar *sql,
             GError **error)
{
  if (mysql_real_query(db, sql, (unsigned long) strlen(sql)) != 0) {
    g_set_error(error,
                PHILATELIST_MIGRATE_ERROR,
                PHILATELIST_MIGRATE_ERROR_IO,
                "mariadb migration execution failed: %s",
                mysql_error(db));
    return FALSE;
  }

  return mariadb_drain_results(db, error);
}

static gboolean
execute_sql(PhilatelistDb *db,
            const gchar *sql,
            GError **error)
{
  switch (db->backend) {
    case PHILATELIST_DB_BACKEND_SQLITE:
      return sqlite_exec(db->handle.sqlite, sql, error);
    case PHILATELIST_DB_BACKEND_MARIADB:
      return mariadb_exec(db->handle.mariadb, sql, error);
    default:
      return FALSE;
  }
}

static gboolean
begin_transaction(PhilatelistDb *db,
                  GError **error)
{
  switch (db->backend) {
    case PHILATELIST_DB_BACKEND_SQLITE:
      return execute_sql(db, "BEGIN IMMEDIATE;", error);
    case PHILATELIST_DB_BACKEND_MARIADB:
      return execute_sql(db, "START TRANSACTION;", error);
    default:
      return FALSE;
  }
}

static gboolean
commit_transaction(PhilatelistDb *db,
                   GError **error)
{
  return execute_sql(db, "COMMIT;", error);
}

static void
rollback_transaction(PhilatelistDb *db)
{
  GError *ignored = NULL;

  execute_sql(db, "ROLLBACK;", &ignored);
  g_clear_error(&ignored);
}

static gboolean
migration_table_exists(PhilatelistDb *db,
                       gboolean *exists,
                       GError **error)
{
  g_return_val_if_fail(exists != NULL, FALSE);

  *exists = FALSE;

  switch (db->backend) {
    case PHILATELIST_DB_BACKEND_SQLITE: {
      sqlite3_stmt *stmt = NULL;

      if (sqlite3_prepare_v2(db->handle.sqlite,
                             "SELECT 1 FROM sqlite_master WHERE type='table' AND name='schema_migrations' LIMIT 1",
                             -1,
                             &stmt,
                             NULL) != SQLITE_OK) {
        g_set_error(error,
                    PHILATELIST_MIGRATE_ERROR,
                    PHILATELIST_MIGRATE_ERROR_IO,
                    "failed to inspect sqlite schema_migrations");
        return FALSE;
      }

      *exists = sqlite3_step(stmt) == SQLITE_ROW;
      sqlite3_finalize(stmt);
      return TRUE;
    }

    case PHILATELIST_DB_BACKEND_MARIADB: {
      MYSQL_RES *result = NULL;

      if (mysql_real_query(db->handle.mariadb,
                           "SELECT 1 FROM information_schema.tables "
                           "WHERE table_schema = DATABASE() AND table_name = 'schema_migrations' LIMIT 1",
                           (unsigned long) strlen(
                             "SELECT 1 FROM information_schema.tables "
                             "WHERE table_schema = DATABASE() AND table_name = 'schema_migrations' LIMIT 1")) != 0) {
        g_set_error(error,
                    PHILATELIST_MIGRATE_ERROR,
                    PHILATELIST_MIGRATE_ERROR_IO,
                    "failed to inspect mariadb schema_migrations: %s",
                    mysql_error(db->handle.mariadb));
        return FALSE;
      }

      result = mysql_store_result(db->handle.mariadb);
      *exists = result != NULL && mysql_num_rows(result) > 0;
      if (result != NULL) {
        mysql_free_result(result);
      }
      return mariadb_drain_results(db->handle.mariadb, error);
    }

    default:
      return FALSE;
  }
}

static gboolean
migration_is_applied(PhilatelistDb *db,
                     guint version,
                     gboolean *applied,
                     GError **error)
{
  g_return_val_if_fail(applied != NULL, FALSE);

  *applied = FALSE;

  switch (db->backend) {
    case PHILATELIST_DB_BACKEND_SQLITE: {
      sqlite3_stmt *stmt = NULL;

      if (sqlite3_prepare_v2(db->handle.sqlite,
                             "SELECT 1 FROM schema_migrations WHERE version = ? LIMIT 1",
                             -1,
                             &stmt,
                             NULL) != SQLITE_OK) {
        g_set_error(error,
                    PHILATELIST_MIGRATE_ERROR,
                    PHILATELIST_MIGRATE_ERROR_IO,
                    "failed to prepare sqlite migration lookup");
        return FALSE;
      }

      sqlite3_bind_int(stmt, 1, (int) version);
      *applied = sqlite3_step(stmt) == SQLITE_ROW;
      sqlite3_finalize(stmt);
      return TRUE;
    }

    case PHILATELIST_DB_BACKEND_MARIADB: {
      gchar *sql = g_strdup_printf("SELECT 1 FROM schema_migrations WHERE version = %u LIMIT 1", version);
      MYSQL_RES *result = NULL;

      if (mysql_real_query(db->handle.mariadb, sql, (unsigned long) strlen(sql)) != 0) {
        g_set_error(error,
                    PHILATELIST_MIGRATE_ERROR,
                    PHILATELIST_MIGRATE_ERROR_IO,
                    "failed to query mariadb migration state: %s",
                    mysql_error(db->handle.mariadb));
        g_free(sql);
        return FALSE;
      }

      result = mysql_store_result(db->handle.mariadb);
      *applied = result != NULL && mysql_num_rows(result) > 0;
      if (result != NULL) {
        mysql_free_result(result);
      }
      g_free(sql);
      return mariadb_drain_results(db->handle.mariadb, error);
    }

    default:
      return FALSE;
  }
}

static gboolean
record_migration(PhilatelistDb *db,
                 const PhilatelistMigration *migration,
                 GError **error)
{
  switch (db->backend) {
    case PHILATELIST_DB_BACKEND_SQLITE: {
      sqlite3_stmt *stmt = NULL;
      gboolean ok = FALSE;

      if (sqlite3_prepare_v2(db->handle.sqlite,
                             "INSERT INTO schema_migrations(version, name, applied_at) "
                             "VALUES (?, ?, CURRENT_TIMESTAMP)",
                             -1,
                             &stmt,
                             NULL) != SQLITE_OK) {
        g_set_error(error,
                    PHILATELIST_MIGRATE_ERROR,
                    PHILATELIST_MIGRATE_ERROR_IO,
                    "failed to prepare sqlite migration record insert");
        return FALSE;
      }

      sqlite3_bind_int(stmt, 1, (int) migration->version);
      sqlite3_bind_text(stmt, 2, migration->name, -1, SQLITE_TRANSIENT);
      ok = sqlite3_step(stmt) == SQLITE_DONE;
      if (!ok) {
        g_set_error(error,
                    PHILATELIST_MIGRATE_ERROR,
                    PHILATELIST_MIGRATE_ERROR_IO,
                    "failed to record sqlite migration");
      }
      sqlite3_finalize(stmt);
      return ok;
    }

    case PHILATELIST_DB_BACKEND_MARIADB: {
      gchar escaped_name[512];
      gchar *sql = NULL;
      unsigned long escaped_length = 0;
      gboolean ok = FALSE;

      escaped_length = mysql_real_escape_string(db->handle.mariadb,
                                                escaped_name,
                                                migration->name,
                                                (unsigned long) strlen(migration->name));
      sql = g_strdup_printf(
        "INSERT INTO schema_migrations(version, name, applied_at) "
        "VALUES (%u, '%.*s', CURRENT_TIMESTAMP)",
        migration->version,
        (int) escaped_length,
        escaped_name);
      ok = mariadb_exec(db->handle.mariadb, sql, error);
      g_free(sql);
      return ok;
    }

    default:
      return FALSE;
  }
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
  PhilatelistDb *db = NULL;
  gboolean table_exists = FALSE;
  guint count = 0;

  g_return_val_if_fail(config != NULL, FALSE);

  if (applied_count != NULL) {
    *applied_count = 0;
  }

  db = philatelist_db_open(config, error);
  if (db == NULL) {
    return FALSE;
  }

  plan = philatelist_migrate_discover(config->migration_dir, config->db_backend, error);
  if (plan == NULL) {
    philatelist_db_close(db);
    return FALSE;
  }

  if (!migration_table_exists(db, &table_exists, error)) {
    philatelist_migration_plan_free(plan);
    philatelist_db_close(db);
    return FALSE;
  }

  for (guint i = 0; i < philatelist_migration_plan_length(plan); i++) {
    const PhilatelistMigration *migration = philatelist_migration_plan_get(plan, i);
    gboolean applied = FALSE;
    gchar *sql = NULL;

    if (table_exists && !migration_is_applied(db, migration->version, &applied, error)) {
      philatelist_migration_plan_free(plan);
      philatelist_db_close(db);
      return FALSE;
    }

    if (applied) {
      continue;
    }

    if (!g_file_get_contents(migration->path, &sql, NULL, error)) {
      philatelist_migration_plan_free(plan);
      philatelist_db_close(db);
      return FALSE;
    }

    if (!begin_transaction(db, error) ||
        !execute_sql(db, sql, error) ||
        !record_migration(db, migration, error) ||
        !commit_transaction(db, error)) {
      rollback_transaction(db);
      g_free(sql);
      philatelist_migration_plan_free(plan);
      philatelist_db_close(db);
      return FALSE;
    }

    g_free(sql);
    table_exists = TRUE;
    count++;
  }

  philatelist_migration_plan_free(plan);
  philatelist_db_close(db);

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
