#ifndef PHILATELIST_ORM_H
#define PHILATELIST_ORM_H

#include <glib.h>
#include <libgda/libgda.h>

#include "philatelist/config.h"

G_BEGIN_DECLS

#define PHILATELIST_ORM_ERROR philatelist_orm_error_quark()

typedef struct _PhilatelistOrm PhilatelistOrm;

typedef enum {
  PHILATELIST_ORM_ERROR_INVALID_CONFIG,
  PHILATELIST_ORM_ERROR_OPEN_FAILED,
  PHILATELIST_ORM_ERROR_PREPARE_FAILED,
  PHILATELIST_ORM_ERROR_EXECUTE_FAILED,
  PHILATELIST_ORM_ERROR_NO_PROVIDER
} PhilatelistOrmError;

GQuark philatelist_orm_error_quark(void);

const gchar *philatelist_orm_provider_name_for_backend(PhilatelistDbBackend backend);

PhilatelistOrm *philatelist_orm_open(const PhilatelistConfig *config,
                                     GError **error);

const gchar *philatelist_orm_provider_name(const PhilatelistOrm *orm);

GdaConnection *philatelist_orm_connection(const PhilatelistOrm *orm);

GdaStatement *philatelist_orm_parse_statement(PhilatelistOrm *orm,
                                              const gchar *sql,
                                              GdaSet **params,
                                              GError **error);

gint philatelist_orm_execute_non_select(PhilatelistOrm *orm,
                                        const gchar *sql,
                                        GError **error);

GdaDataModel *philatelist_orm_execute_select(PhilatelistOrm *orm,
                                             const gchar *sql,
                                             GError **error);

GdaDataModel *philatelist_orm_statement_execute_select(PhilatelistOrm *orm,
                                                       GdaStatement *stmt,
                                                       GdaSet *params,
                                                       GError **error);

gint philatelist_orm_statement_execute_non_select(PhilatelistOrm *orm,
                                                  GdaStatement *stmt,
                                                  GdaSet *params,
                                                  GError **error);

gboolean philatelist_orm_begin(PhilatelistOrm *orm,
                               GError **error);

gboolean philatelist_orm_commit(PhilatelistOrm *orm,
                                GError **error);

gint64 philatelist_orm_value_as_int64(const GValue *value);

gchar *philatelist_orm_value_dup_string(const GValue *value);

void philatelist_orm_rollback(PhilatelistOrm *orm);

void philatelist_orm_close(PhilatelistOrm *orm);

G_END_DECLS

#endif
