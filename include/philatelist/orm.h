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

gboolean philatelist_orm_validate_config(const PhilatelistConfig *config,
                                         GError **error);

gchar *philatelist_orm_describe_target(const PhilatelistConfig *config);

const gchar *philatelist_orm_provider_name_for_backend(PhilatelistDbBackend backend);

PhilatelistOrm *philatelist_orm_open(const PhilatelistConfig *config,
                                     GError **error);

PhilatelistOrm *philatelist_orm_open_raw(const PhilatelistConfig *config,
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

/* libgda 对非查询语句会返回三类结果：
 * >= 0 表示有明确的受影响行数；
 * -2 表示执行成功，但 provider 不返回受影响行数；
 * -1 才表示执行失败。
 * 这个 helper 用来把这层语义收口，避免各模块自己猜返回值。 */
gboolean philatelist_orm_non_select_succeeded(gint changed_rows);

gboolean philatelist_orm_execute_batch_sql(PhilatelistOrm *orm,
                                           const gchar *sql,
                                           GError **error);

gboolean philatelist_orm_begin(PhilatelistOrm *orm,
                               GError **error);

gboolean philatelist_orm_commit(PhilatelistOrm *orm,
                                GError **error);

gint64 philatelist_orm_value_as_int64(const GValue *value);

gchar *philatelist_orm_value_dup_string(const GValue *value);

void philatelist_orm_rollback(PhilatelistOrm *orm);

void philatelist_orm_close(PhilatelistOrm *orm);

gboolean philatelist_orm_bind_string(GdaSet *params,
                                     const gchar *name,
                                     const gchar *value,
                                     GError **error);

gboolean philatelist_orm_bind_int64(GdaSet *params,
                                    const gchar *name,
                                    gint64 value,
                                    GError **error);

gboolean philatelist_orm_bind_int(GdaSet *params,
                                  const gchar *name,
                                  gint value,
                                  GError **error);

const GValue *philatelist_orm_model_get_value(GdaDataModel *model,
                                              gint column,
                                              gint row,
                                              GError **error);

gint64 philatelist_orm_model_get_int64(GdaDataModel *model,
                                       gint column,
                                       gint row,
                                       GError **error);

gchar *philatelist_orm_model_dup_string(GdaDataModel *model,
                                        gint column,
                                        gint row,
                                        GError **error);

gboolean philatelist_orm_last_insert_id(PhilatelistOrm *orm,
                                        gint64 *id,
                                        GError **error);

G_END_DECLS

#endif
