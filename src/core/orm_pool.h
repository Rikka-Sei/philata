#ifndef PHILATA_ORM_POOL_H
#define PHILATA_ORM_POOL_H

#include <glib.h>

#include "philata/config.h"
#include "philata/orm.h"

G_BEGIN_DECLS

void philata_orm_pool_init(const PhilataConfig *config, guint max_size);
void philata_orm_pool_shutdown(void);
PhilataOrm *philata_orm_pool_acquire(GError **error);
void philata_orm_pool_release(PhilataOrm *orm);
gboolean philata_orm_pool_is_active(void);

G_END_DECLS

#endif
