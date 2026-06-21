#ifndef PHILATA_ORM_H
#define PHILATA_ORM_H

#include <glib.h>
#include <libgda/libgda.h>

#include "philata/config.h"

G_BEGIN_DECLS

#define PHILATA_ORM_ERROR philata_orm_error_quark()

typedef struct _PhilataOrm PhilataOrm;

typedef enum {
  PHILATA_ORM_ERROR_INVALID_CONFIG,
  PHILATA_ORM_ERROR_OPEN_FAILED,
  PHILATA_ORM_ERROR_PREPARE_FAILED,
  PHILATA_ORM_ERROR_EXECUTE_FAILED,
  PHILATA_ORM_ERROR_NO_PROVIDER
} PhilataOrmError;

GQuark philata_orm_error_quark(void);

gboolean philata_orm_validate_config(const PhilataConfig *config,
                                         GError **error);

gchar *philata_orm_describe_target(const PhilataConfig *config);

const gchar *philata_orm_provider_name_for_backend(PhilataDbBackend backend);

PhilataOrm *philata_orm_open(const PhilataConfig *config,
                                     GError **error);

PhilataOrm *philata_orm_open_raw(const PhilataConfig *config,
                                         GError **error);

const gchar *philata_orm_provider_name(const PhilataOrm *orm);

GdaConnection *philata_orm_connection(const PhilataOrm *orm);

GdaStatement *philata_orm_parse_statement(PhilataOrm *orm,
                                              const gchar *sql,
                                              GdaSet **params,
                                              GError **error);

gint philata_orm_execute_non_select(PhilataOrm *orm,
                                        const gchar *sql,
                                        GError **error);

GdaDataModel *philata_orm_execute_select(PhilataOrm *orm,
                                             const gchar *sql,
                                             GError **error);

GdaDataModel *philata_orm_statement_execute_select(PhilataOrm *orm,
                                                       GdaStatement *stmt,
                                                       GdaSet *params,
                                                       GError **error);

gint philata_orm_statement_execute_non_select(PhilataOrm *orm,
                                                  GdaStatement *stmt,
                                                  GdaSet *params,
                                                  GError **error);

/* libgda 对非查询语句会返回三类结果：
 * >= 0 表示有明确的受影响行数；
 * -2 表示执行成功，但 provider 不返回受影响行数；
 * -1 才表示执行失败。
 * 这个 helper 用来把这层语义收口，避免各模块自己猜返回值。 */
gboolean philata_orm_non_select_succeeded(gint changed_rows);

gboolean philata_orm_execute_batch_sql(PhilataOrm *orm,
                                           const gchar *sql,
                                           GError **error);

gboolean philata_orm_begin(PhilataOrm *orm,
                               GError **error);

gboolean philata_orm_commit(PhilataOrm *orm,
                                GError **error);

gint64 philata_orm_value_as_int64(const GValue *value);

gchar *philata_orm_value_dup_string(const GValue *value);

void philata_orm_rollback(PhilataOrm *orm);

void philata_orm_close(PhilataOrm *orm);

gboolean philata_orm_bind_string(GdaSet *params,
                                     const gchar *name,
                                     const gchar *value,
                                     GError **error);

gboolean philata_orm_bind_int64(GdaSet *params,
                                    const gchar *name,
                                    gint64 value,
                                    GError **error);

gboolean philata_orm_bind_int(GdaSet *params,
                                  const gchar *name,
                                  gint value,
                                  GError **error);

const GValue *philata_orm_model_get_value(GdaDataModel *model,
                                              gint column,
                                              gint row,
                                              GError **error);

gint64 philata_orm_model_get_int64(GdaDataModel *model,
                                       gint column,
                                       gint row,
                                       GError **error);

gchar *philata_orm_model_dup_string(GdaDataModel *model,
                                        gint column,
                                        gint row,
                                        GError **error);

gboolean philata_orm_last_insert_id(PhilataOrm *orm,
                                        gint64 *id,
                                        GError **error);

G_END_DECLS

#endif
