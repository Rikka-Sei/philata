#ifndef PHILATELIST_DB_INTERNAL_H
#define PHILATELIST_DB_INTERNAL_H

#include <mysql.h>
#include <sqlite3.h>

#include "philatelist/db.h"

struct _PhilatelistDb {
  PhilatelistDbBackend backend;
  union {
    sqlite3 *sqlite;
    MYSQL *mariadb;
  } handle;
};

gboolean philatelist_db_sqlite_open_internal(const PhilatelistConfig *config,
                                             PhilatelistDb *db,
                                             GError **error);

void philatelist_db_sqlite_close_internal(PhilatelistDb *db);

gboolean philatelist_db_mariadb_open_internal(const PhilatelistConfig *config,
                                              PhilatelistDb *db,
                                              GError **error);

void philatelist_db_mariadb_close_internal(PhilatelistDb *db);

#endif
