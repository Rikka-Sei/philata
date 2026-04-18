#include "philatelist/db.h"

#include "db_internal.h"

gboolean
philatelist_db_mariadb_open_internal(const PhilatelistConfig *config,
                                     PhilatelistDb *db,
                                     GError **error)
{
  const char *charset = "utf8mb4";

  db->handle.mariadb = mysql_init(NULL);
  if (db->handle.mariadb == NULL) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_OPEN_FAILED,
                "failed to initialize mariadb connector");
    return FALSE;
  }

  mysql_options(db->handle.mariadb, MYSQL_SET_CHARSET_NAME, charset);

  if (mysql_real_connect(db->handle.mariadb,
                         config->mariadb_host,
                         config->mariadb_user,
                         config->mariadb_password,
                         config->mariadb_database,
                         config->mariadb_port,
                         NULL,
                         CLIENT_MULTI_STATEMENTS) == NULL) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_OPEN_FAILED,
                "failed to connect to mariadb: %s",
                mysql_error(db->handle.mariadb));
    mysql_close(db->handle.mariadb);
    db->handle.mariadb = NULL;
    return FALSE;
  }

  return TRUE;
}

void
philatelist_db_mariadb_close_internal(PhilatelistDb *db)
{
  if (db->handle.mariadb != NULL) {
    mysql_close(db->handle.mariadb);
    db->handle.mariadb = NULL;
  }
}
