#include "philatelist/db.h"

#include "db_internal.h"

GQuark
philatelist_db_error_quark(void)
{
  return g_quark_from_static_string("philatelist-db-error");
}

gboolean
philatelist_db_validate_config(const PhilatelistConfig *config,
                               GError **error)
{
  g_return_val_if_fail(config != NULL, FALSE);

  switch (config->db_backend) {
    case PHILATELIST_DB_BACKEND_SQLITE:
      if (config->sqlite_path == NULL || config->sqlite_path[0] == '\0') {
        g_set_error(error,
                    PHILATELIST_DB_ERROR,
                    PHILATELIST_DB_ERROR_INVALID_CONFIG,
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
                    PHILATELIST_DB_ERROR,
                    PHILATELIST_DB_ERROR_INVALID_CONFIG,
                    "mariadb backend requires host, port, database, user, and password");
        return FALSE;
      }
      return TRUE;

    default:
      g_set_error(error,
                  PHILATELIST_DB_ERROR,
                  PHILATELIST_DB_ERROR_INVALID_CONFIG,
                  "unsupported database backend");
      return FALSE;
  }
}

gchar *
philatelist_db_describe_target(const PhilatelistConfig *config)
{
  g_return_val_if_fail(config != NULL, NULL);

  switch (config->db_backend) {
    case PHILATELIST_DB_BACKEND_SQLITE:
      return g_strdup_printf("sqlite://%s", config->sqlite_path != NULL ? config->sqlite_path : "");
    case PHILATELIST_DB_BACKEND_MARIADB:
      return g_strdup_printf("mariadb://%s@%s:%u/%s",
                             config->mariadb_user != NULL ? config->mariadb_user : "",
                             config->mariadb_host != NULL ? config->mariadb_host : "",
                             config->mariadb_port,
                             config->mariadb_database != NULL ? config->mariadb_database : "");
    default:
      return g_strdup("unknown://");
  }
}

PhilatelistDb *
philatelist_db_open(const PhilatelistConfig *config,
                    GError **error)
{
  PhilatelistDb *db = NULL;
  gboolean ok = FALSE;

  if (!philatelist_db_validate_config(config, error)) {
    return NULL;
  }

  db = g_new0(PhilatelistDb, 1);
  db->backend = config->db_backend;

  switch (config->db_backend) {
    case PHILATELIST_DB_BACKEND_SQLITE:
      ok = philatelist_db_sqlite_open_internal(config, db, error);
      break;
    case PHILATELIST_DB_BACKEND_MARIADB:
      ok = philatelist_db_mariadb_open_internal(config, db, error);
      break;
    default:
      ok = FALSE;
      break;
  }

  if (!ok) {
    g_free(db);
    return NULL;
  }

  return db;
}

PhilatelistDbBackend
philatelist_db_backend(const PhilatelistDb *db)
{
  g_return_val_if_fail(db != NULL, PHILATELIST_DB_BACKEND_SQLITE);

  return db->backend;
}

void
philatelist_db_close(PhilatelistDb *db)
{
  if (db == NULL) {
    return;
  }

  switch (db->backend) {
    case PHILATELIST_DB_BACKEND_SQLITE:
      philatelist_db_sqlite_close_internal(db);
      break;
    case PHILATELIST_DB_BACKEND_MARIADB:
      philatelist_db_mariadb_close_internal(db);
      break;
    default:
      break;
  }

  g_free(db);
}
