#include "orm_pool.h"

#include "log.h"

static GMutex pool_mutex;
static GQueue *pool_idle = NULL;
static guint pool_active = 0;
static guint pool_max = 10;
static const PhilataConfig *pool_config = NULL;

void
philata_orm_pool_init(const PhilataConfig *config, guint max_size)
{
  g_mutex_lock(&pool_mutex);
  pool_config = config;
  pool_max = max_size > 0 ? max_size : 10;
  if (pool_idle != NULL)
    g_queue_free(pool_idle);
  pool_idle = g_queue_new();
  pool_active = 0;
  g_mutex_unlock(&pool_mutex);
  philata_log_info("ORM pool initialized: max=%u", pool_max);
}

void
philata_orm_pool_shutdown(void)
{
  g_mutex_lock(&pool_mutex);
  while (pool_idle != NULL && !g_queue_is_empty(pool_idle)) {
    PhilataOrm *orm = g_queue_pop_head(pool_idle);
    if (orm != NULL)
      philata_orm_close(orm);
  }
  if (pool_idle != NULL) {
    g_queue_free(pool_idle);
    pool_idle = NULL;
  }
  pool_config = NULL;
  pool_max = 0;
  pool_active = 0;
  g_mutex_unlock(&pool_mutex);
}

gboolean
philata_orm_pool_is_active(void)
{
  gboolean active;
  g_mutex_lock(&pool_mutex);
  active = pool_config != NULL;
  g_mutex_unlock(&pool_mutex);
  return active;
}

PhilataOrm *
philata_orm_pool_acquire(GError **error)
{
  PhilataOrm *orm = NULL;

  g_mutex_lock(&pool_mutex);

  if (!g_queue_is_empty(pool_idle)) {
    orm = g_queue_pop_head(pool_idle);
    pool_active++;
    g_mutex_unlock(&pool_mutex);
    philata_log_debug("pool: reuse connection, active=%u/%u", pool_active, pool_max);
    return orm;
  }

  if (pool_active >= pool_max) {
    g_mutex_unlock(&pool_mutex);
    g_set_error(error, PHILATA_ORM_ERROR, PHILATA_ORM_ERROR_OPEN_FAILED,
                "connection pool exhausted: %u/%u", pool_active, pool_max);
    return NULL;
  }

  pool_active++;
  g_mutex_unlock(&pool_mutex);

  orm = philata_orm_open_raw(pool_config, error);
  if (orm == NULL) {
    g_mutex_lock(&pool_mutex);
    pool_active--;
    g_mutex_unlock(&pool_mutex);
    return NULL;
  }

  philata_log_debug("pool: new connection, active=%u/%u", pool_active, pool_max);
  return orm;
}

void
philata_orm_pool_release(PhilataOrm *orm)
{
  if (orm == NULL) return;

  g_mutex_lock(&pool_mutex);
  g_queue_push_tail(pool_idle, orm);
  pool_active--;
  g_mutex_unlock(&pool_mutex);
}
