#include "philatelist/rate_limit.h"

/* 不活跃 key 的软上限：超过即顺手清理已补满的桶，防止轮换 key（如伪造源 IP）
 * 造成内存无界增长。该清理是无损的——补满的桶与从未见过的 key 完全等价。 */
#define PHILATELIST_RATE_LIMIT_SOFT_CAP 4096

typedef struct {
  gdouble tokens;
  gint64 last_usec;
} Bucket;

struct PhilatelistRateLimiter {
  GHashTable *buckets;
  GMutex lock;
  gdouble capacity;
  gint64 window_usec;
};

PhilatelistRateLimiter *
philatelist_rate_limiter_new(guint capacity, gint64 window_usec)
{
  PhilatelistRateLimiter *limiter;

  g_return_val_if_fail(capacity > 0, NULL);
  g_return_val_if_fail(window_usec > 0, NULL);

  limiter = g_new0(PhilatelistRateLimiter, 1);
  limiter->buckets = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, g_free);
  g_mutex_init(&limiter->lock);
  limiter->capacity = (gdouble) capacity;
  limiter->window_usec = window_usec;
  return limiter;
}

void
philatelist_rate_limiter_free(PhilatelistRateLimiter *limiter)
{
  if (limiter == NULL) {
    return;
  }
  g_hash_table_destroy(limiter->buckets);
  g_mutex_clear(&limiter->lock);
  g_free(limiter);
}

static gboolean
bucket_is_full(gpointer key, gpointer value, gpointer user_data)
{
  const Bucket *bucket = value;
  const PhilatelistRateLimiter *limiter = user_data;

  (void) key;
  return bucket->tokens >= limiter->capacity;
}

gboolean
philatelist_rate_limiter_allow(PhilatelistRateLimiter *limiter,
                               const gchar *key,
                               gint64 now_usec)
{
  Bucket *bucket;
  gboolean allowed;

  g_return_val_if_fail(limiter != NULL, FALSE);
  g_return_val_if_fail(key != NULL, FALSE);

  g_mutex_lock(&limiter->lock);

  bucket = g_hash_table_lookup(limiter->buckets, key);
  if (bucket == NULL) {
    if (g_hash_table_size(limiter->buckets) >= PHILATELIST_RATE_LIMIT_SOFT_CAP) {
      g_hash_table_foreach_remove(limiter->buckets, bucket_is_full, limiter);
    }
    bucket = g_new0(Bucket, 1);
    bucket->tokens = limiter->capacity;
    bucket->last_usec = now_usec;
    g_hash_table_insert(limiter->buckets, g_strdup(key), bucket);
  } else if (now_usec > bucket->last_usec) {
    /* 按经过的时间匀速补充令牌，并以容量为上限钳制（限制突发）。 */
    gdouble refill = (gdouble) (now_usec - bucket->last_usec)
                     * limiter->capacity / (gdouble) limiter->window_usec;

    bucket->tokens = MIN(limiter->capacity, bucket->tokens + refill);
    bucket->last_usec = now_usec;
  }

  if (bucket->tokens >= 1.0) {
    bucket->tokens -= 1.0;
    allowed = TRUE;
  } else {
    allowed = FALSE;
  }

  g_mutex_unlock(&limiter->lock);
  return allowed;
}
