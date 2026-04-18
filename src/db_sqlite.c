#include "philatelist/db.h"

#include "db_internal.h"

gboolean
philatelist_db_sqlite_open_internal(const PhilatelistConfig *config,
                                    PhilatelistDb *db,
                                    GError **error)
{
  int rc = SQLITE_ERROR;

  rc = sqlite3_open_v2(config->sqlite_path,
                       &db->handle.sqlite,
                       SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE | SQLITE_OPEN_FULLMUTEX,
                       NULL);
  if (rc != SQLITE_OK) {
    g_set_error(error,
                PHILATELIST_DB_ERROR,
                PHILATELIST_DB_ERROR_OPEN_FAILED,
                "failed to open sqlite database: %s",
                db->handle.sqlite != NULL ? sqlite3_errmsg(db->handle.sqlite) : "unknown error");
    if (db->handle.sqlite != NULL) {
      sqlite3_close(db->handle.sqlite);
      db->handle.sqlite = NULL;
    }
    return FALSE;
  }

  return TRUE;
}

void
philatelist_db_sqlite_close_internal(PhilatelistDb *db)
{
  if (db->handle.sqlite != NULL) {
    sqlite3_close(db->handle.sqlite);
    db->handle.sqlite = NULL;
  }
}
