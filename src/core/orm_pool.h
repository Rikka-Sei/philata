#ifndef PHILATELIST_ORM_POOL_H
#define PHILATELIST_ORM_POOL_H

#include <glib.h>

#include "philatelist/config.h"
#include "philatelist/orm.h"

G_BEGIN_DECLS

void philatelist_orm_pool_init(const PhilatelistConfig *config, guint max_size);
void philatelist_orm_pool_shutdown(void);
PhilatelistOrm *philatelist_orm_pool_acquire(GError **error);
void philatelist_orm_pool_release(PhilatelistOrm *orm);
gboolean philatelist_orm_pool_is_active(void);

G_END_DECLS

#endif
