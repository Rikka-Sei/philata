#include "philatelist/orm.h"

#include <libgda/sql-parser/gda-sql-parser.h>

#include "orm_pool.h"

struct _PhilatelistOrm {
  GdaConnection *connection;
  gchar *provider_name;
};

gboolean
philatelist_orm_validate_config(const PhilatelistConfig *config,
                                GError **error)
{
  if (config == NULL) {
    g_set_error(error,
                PHILATELIST_ORM_ERROR,
                PHILATELIST_ORM_ERROR_INVALID_CONFIG,
                "configuration is required");
    return FALSE;
  }

  switch (config->db_backend) {
    case PHILATELIST_DB_BACKEND_SQLITE:
      if (config->sqlite_path == NULL || config->sqlite_path[0] == '\0') {
        g_set_error(error,
                    PHILATELIST_ORM_ERROR,
                    PHILATELIST_ORM_ERROR_INVALID_CONFIG,
                    "sqlite backend requires sqlite_path");
        return FALSE;
      }
      return TRUE;

    case PHILATELIST_DB_BACKEND_MARIADB:
      if (config->mariadb_host == NULL || config->mariadb_host[0] == '\0' ||
          config->mariadb_port == 0 ||
          config->mariadb_database == NULL || config->mariadb_database[0] == '\0' ||
          config->mariadb_user == NULL || config->mariadb_user[0] == '\0' ||
          config->mariadb_password == NULL) {
        g_set_error(error,
                    PHILATELIST_ORM_ERROR,
                    PHILATELIST_ORM_ERROR_INVALID_CONFIG,
                    "mysql backend requires host, port, database, user and password");
        return FALSE;
      }
      return TRUE;

    default:
      g_set_error(error,
                  PHILATELIST_ORM_ERROR,
                  PHILATELIST_ORM_ERROR_INVALID_CONFIG,
                  "unsupported database backend");
      return FALSE;
  }
}

gchar *
philatelist_orm_describe_target(const PhilatelistConfig *config)
{
  g_return_val_if_fail(config != NULL, g_strdup("unknown://"));

  switch (config->db_backend) {
    case PHILATELIST_DB_BACKEND_SQLITE:
      return g_strdup_printf("sqlite://%s", config->sqlite_path != NULL ? config->sqlite_path : "");
    case PHILATELIST_DB_BACKEND_MARIADB:
      /* libgda 的 provider 名是 MySQL，这里统一用 mysql:// 表示实际连接目标。 */
      return g_strdup_printf("mysql://%s@%s:%u/%s",
                             config->mariadb_user != NULL ? config->mariadb_user : "",
                             config->mariadb_host != NULL ? config->mariadb_host : "",
                             config->mariadb_port,
                             config->mariadb_database != NULL ? config->mariadb_database : "");
    default:
      return g_strdup("unknown://");
  }
}

static gchar *
build_connection_string(const PhilatelistConfig *config)
{
  switch (config->db_backend) {
    case PHILATELIST_DB_BACKEND_SQLITE: {
      gchar *dir = g_path_get_dirname(config->sqlite_path);
      gchar *base = g_path_get_basename(config->sqlite_path);
      gchar *dot = strrchr(base, '.');
      gchar *cnc_string = NULL;

      if (dot != NULL && g_strcmp0(dot, ".db") == 0) {
        *dot = '\0';
      }

      cnc_string = g_strdup_printf("DB_DIR=%s;DB_NAME=%s", dir, base);
      g_free(dir);
      g_free(base);
      return cnc_string;
    }
    case PHILATELIST_DB_BACKEND_MARIADB:
      return g_strdup_printf("HOST=%s;PORT=%u;DB_NAME=%s",
                             config->mariadb_host,
                             config->mariadb_port,
                             config->mariadb_database);
    default:
      return NULL;
  }
}

static gchar *
build_auth_string(const PhilatelistConfig *config)
{
  switch (config->db_backend) {
    case PHILATELIST_DB_BACKEND_SQLITE:
      return NULL;
    case PHILATELIST_DB_BACKEND_MARIADB:
      return g_strdup_printf("USERNAME=%s;PASSWORD=%s",
                             config->mariadb_user,
                             config->mariadb_password);
    default:
      return NULL;
  }
}

const gchar *
philatelist_orm_provider_name_for_backend(PhilatelistDbBackend backend)
{
  switch (backend) {
    case PHILATELIST_DB_BACKEND_SQLITE:
      return "SQLite";
    case PHILATELIST_DB_BACKEND_MARIADB:
      return "MySQL";
    default:
      return NULL;
  }
}

GQuark
philatelist_orm_error_quark(void)
{
  return g_quark_from_static_string("philatelist-orm-error");
}

PhilatelistOrm *
philatelist_orm_open(const PhilatelistConfig *config,
                     GError **error)
{
  if (philatelist_orm_pool_is_active())
    return philatelist_orm_pool_acquire(error);
  return philatelist_orm_open_raw(config, error);
}

PhilatelistOrm *
philatelist_orm_open_raw(const PhilatelistConfig *config,
                         GError **error)
{
  PhilatelistOrm *orm = NULL;
  const gchar *provider_name = NULL;
  gchar *cnc_string = NULL;
  gchar *auth_string = NULL;

  if (!philatelist_orm_validate_config(config, error)) {
    return NULL;
  }

  provider_name = philatelist_orm_provider_name_for_backend(config->db_backend);
  if (provider_name == NULL) {
    g_set_error(error,
                PHILATELIST_ORM_ERROR,
                PHILATELIST_ORM_ERROR_NO_PROVIDER,
                "no provider configured for backend");
    return NULL;
  }

  cnc_string = build_connection_string(config);
  auth_string = build_auth_string(config);
  orm = g_new0(PhilatelistOrm, 1);
  orm->provider_name = g_strdup(provider_name);
  orm->connection = gda_connection_open_from_string(provider_name,
                                                    cnc_string,
                                                    auth_string,
                                                    GDA_CONNECTION_OPTIONS_NONE,
                                                    error);
  g_free(cnc_string);
  g_free(auth_string);

  if (orm->connection == NULL) {
    g_free(orm->provider_name);
    g_free(orm);
    return NULL;
  }

  return orm;
}

const gchar *
philatelist_orm_provider_name(const PhilatelistOrm *orm)
{
  g_return_val_if_fail(orm != NULL, NULL);
  return orm->provider_name;
}

GdaConnection *
philatelist_orm_connection(const PhilatelistOrm *orm)
{
  g_return_val_if_fail(orm != NULL, NULL);
  return orm->connection;
}

GdaStatement *
philatelist_orm_parse_statement(PhilatelistOrm *orm,
                                const gchar *sql,
                                GdaSet **params,
                                GError **error)
{
  GdaStatement *stmt = NULL;

  g_return_val_if_fail(orm != NULL, NULL);
  g_return_val_if_fail(sql != NULL, NULL);

  stmt = gda_connection_parse_sql_string(orm->connection, sql, params, error);
  if (stmt == NULL && error != NULL && *error == NULL) {
    g_set_error(error,
                PHILATELIST_ORM_ERROR,
                PHILATELIST_ORM_ERROR_PREPARE_FAILED,
                "failed to parse SQL statement");
  }

  return stmt;
}

gint
philatelist_orm_execute_non_select(PhilatelistOrm *orm,
                                   const gchar *sql,
                                   GError **error)
{
  gint changed = 0;

  g_return_val_if_fail(orm != NULL, -1);
  g_return_val_if_fail(sql != NULL, -1);

  changed = gda_connection_execute_non_select_command(orm->connection, sql, error);
  return changed;
}

GdaDataModel *
philatelist_orm_execute_select(PhilatelistOrm *orm,
                               const gchar *sql,
                               GError **error)
{
  g_return_val_if_fail(orm != NULL, NULL);
  g_return_val_if_fail(sql != NULL, NULL);

  return gda_connection_execute_select_command(orm->connection, sql, error);
}

GdaDataModel *
philatelist_orm_statement_execute_select(PhilatelistOrm *orm,
                                         GdaStatement *stmt,
                                         GdaSet *params,
                                         GError **error)
{
  g_return_val_if_fail(orm != NULL, NULL);
  g_return_val_if_fail(stmt != NULL, NULL);

  return gda_connection_statement_execute_select(orm->connection, stmt, params, error);
}

gint
philatelist_orm_statement_execute_non_select(PhilatelistOrm *orm,
                                             GdaStatement *stmt,
                                             GdaSet *params,
                                             GError **error)
{
  g_return_val_if_fail(orm != NULL, -1);
  g_return_val_if_fail(stmt != NULL, -1);

  return gda_connection_statement_execute_non_select(orm->connection, stmt, params, NULL, error);
}

gboolean
philatelist_orm_non_select_succeeded(gint changed_rows)
{
  /* libgda 用 -2 表示“执行成功，但后端没有返回受影响行数”。
   * 对迁移 DDL 这类语句来说，这也是成功，只有 -1 才是失败。 */
  return changed_rows != -1;
}

gboolean
philatelist_orm_execute_batch_sql(PhilatelistOrm *orm,
                                  const gchar *sql,
                                  GError **error)
{
  GdaSqlParser *parser = NULL;
  GdaBatch *batch = NULL;
  const GSList *statements = NULL;

  g_return_val_if_fail(orm != NULL, FALSE);
  g_return_val_if_fail(sql != NULL, FALSE);

  /* 迁移脚本这类 trusted SQL 需要批量执行，这里统一由 ORM 层处理。 */
  parser = gda_connection_create_parser(orm->connection);
  if (parser == NULL) {
    parser = gda_sql_parser_new();
  }

  batch = gda_sql_parser_parse_string_as_batch(parser, sql, NULL, error);
  g_object_unref(parser);
  if (batch == NULL) {
    return FALSE;
  }

  statements = gda_batch_get_statements(batch);
  for (const GSList *node = statements; node != NULL; node = node->next) {
    GdaStatement *stmt = node->data;

    if (!philatelist_orm_non_select_succeeded(
          philatelist_orm_statement_execute_non_select(orm, stmt, NULL, error))) {
      g_object_unref(batch);
      return FALSE;
    }
  }

  g_object_unref(batch);
  return TRUE;
}

gboolean
philatelist_orm_begin(PhilatelistOrm *orm,
                      GError **error)
{
  g_return_val_if_fail(orm != NULL, FALSE);
  return gda_connection_begin_transaction(orm->connection, NULL, GDA_TRANSACTION_ISOLATION_UNKNOWN, error);
}

gboolean
philatelist_orm_commit(PhilatelistOrm *orm,
                       GError **error)
{
  g_return_val_if_fail(orm != NULL, FALSE);
  return gda_connection_commit_transaction(orm->connection, NULL, error);
}

gint64
philatelist_orm_value_as_int64(const GValue *value)
{
  if (value == NULL) {
    return 0;
  }

  if (G_VALUE_HOLDS_INT64(value)) {
    return g_value_get_int64(value);
  }
  if (G_VALUE_HOLDS_INT(value)) {
    return (gint64) g_value_get_int(value);
  }
  if (G_VALUE_HOLDS_UINT(value)) {
    return (gint64) g_value_get_uint(value);
  }
  if (G_VALUE_HOLDS_UINT64(value)) {
    return (gint64) g_value_get_uint64(value);
  }
  if (G_VALUE_HOLDS_LONG(value)) {
    return (gint64) g_value_get_long(value);
  }
  if (G_VALUE_HOLDS_ULONG(value)) {
    return (gint64) g_value_get_ulong(value);
  }

  return 0;
}

gchar *
philatelist_orm_value_dup_string(const GValue *value)
{
  if (value == NULL) {
    return g_strdup("");
  }

  return gda_value_stringify(value);
}

void
philatelist_orm_rollback(PhilatelistOrm *orm)
{
  GError *error = NULL;

  if (orm == NULL) {
    return;
  }

  gda_connection_rollback_transaction(orm->connection, NULL, &error);
  g_clear_error(&error);
}

void
philatelist_orm_close(PhilatelistOrm *orm)
{
  if (orm == NULL) {
    return;
  }

  if (philatelist_orm_pool_is_active()) {
    philatelist_orm_pool_release(orm);
    return;
  }

  if (orm->connection != NULL) {
    gda_connection_close(orm->connection);
    g_object_unref(orm->connection);
  }

  g_free(orm->provider_name);
  g_free(orm);
}

static gboolean
bind_value(GdaSet *params,
           const gchar *name,
           const GValue *value,
           GError **error)
{
  GdaHolder *holder = NULL;

  holder = gda_set_get_holder(params, name);
  if (holder == NULL) {
    g_set_error(error,
                PHILATELIST_ORM_ERROR,
                PHILATELIST_ORM_ERROR_PREPARE_FAILED,
                "no holder found for '%s'", name);
    return FALSE;
  }

  gda_holder_set_value(holder, value, error);

  if (!gda_holder_is_valid(holder) && error != NULL && *error == NULL) {
    g_set_error(error,
                PHILATELIST_ORM_ERROR,
                PHILATELIST_ORM_ERROR_EXECUTE_FAILED,
                "failed to bind '%s'", name);
    return FALSE;
  }

  return TRUE;
}

gboolean
philatelist_orm_bind_string(GdaSet *params,
                            const gchar *name,
                            const gchar *value,
                            GError **error)
{
  GValue gvalue = G_VALUE_INIT;

  g_return_val_if_fail(params != NULL, FALSE);
  g_return_val_if_fail(name != NULL, FALSE);

  if (value == NULL) {
    g_set_error(error,
                PHILATELIST_ORM_ERROR,
                PHILATELIST_ORM_ERROR_PREPARE_FAILED,
                "bind_string: null value for '%s'", name);
    return FALSE;
  }

  g_value_init(&gvalue, G_TYPE_STRING);
  g_value_set_string(&gvalue, value);

  return bind_value(params, name, &gvalue, error);
}

gboolean
philatelist_orm_bind_int64(GdaSet *params,
                           const gchar *name,
                           gint64 value,
                           GError **error)
{
  GValue gvalue = G_VALUE_INIT;

  g_return_val_if_fail(params != NULL, FALSE);
  g_return_val_if_fail(name != NULL, FALSE);

  g_value_init(&gvalue, G_TYPE_INT64);
  g_value_set_int64(&gvalue, value);

  return bind_value(params, name, &gvalue, error);
}

gboolean
philatelist_orm_bind_int(GdaSet *params,
                         const gchar *name,
                         gint value,
                         GError **error)
{
  GValue gvalue = G_VALUE_INIT;

  g_return_val_if_fail(params != NULL, FALSE);
  g_return_val_if_fail(name != NULL, FALSE);

  g_value_init(&gvalue, G_TYPE_INT);
  g_value_set_int(&gvalue, value);

  return bind_value(params, name, &gvalue, error);
}

const GValue *
philatelist_orm_model_get_value(GdaDataModel *model,
                                gint column,
                                gint row,
                                GError **error)
{
  g_return_val_if_fail(model != NULL, NULL);

  return gda_data_model_get_value_at(model, column, row, error);
}

gint64
philatelist_orm_model_get_int64(GdaDataModel *model,
                                gint column,
                                gint row,
                                GError **error)
{
  const GValue *value = NULL;

  value = philatelist_orm_model_get_value(model, column, row, error);
  if (value == NULL) {
    return 0;
  }

  return philatelist_orm_value_as_int64(value);
}

gchar *
philatelist_orm_model_dup_string(GdaDataModel *model,
                                 gint column,
                                 gint row,
                                 GError **error)
{
  const GValue *value = NULL;

  value = philatelist_orm_model_get_value(model, column, row, error);
  if (value == NULL) {
    return g_strdup("");
  }

  return philatelist_orm_value_dup_string(value);
}

gboolean
philatelist_orm_last_insert_id(PhilatelistOrm *orm,
                               gint64 *id,
                               GError **error)
{
  GdaDataModel *model = NULL;
  const gchar *sql = NULL;

  g_return_val_if_fail(orm != NULL, FALSE);
  g_return_val_if_fail(id != NULL, FALSE);

  if (g_strcmp0(orm->provider_name, "SQLite") == 0) {
    sql = "SELECT last_insert_rowid()";
  } else {
    sql = "SELECT LAST_INSERT_ID()";
  }

  model = philatelist_orm_execute_select(orm, sql, error);
  if (model == NULL) {
    return FALSE;
  }

  *id = philatelist_orm_model_get_int64(model, 0, 0, error);
  g_object_unref(model);

  if (error != NULL && *error != NULL) {
    return FALSE;
  }

  return TRUE;
}
