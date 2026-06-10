#ifndef PHILATELIST_RATE_LIMIT_H
#define PHILATELIST_RATE_LIMIT_H

#include <glib.h>

G_BEGIN_DECLS

typedef struct PhilatelistRateLimiter PhilatelistRateLimiter;

/* 基于令牌桶的速率限制器。桶容量为 capacity（即允许的突发上限），令牌按
 * capacity 个 / window_usec 微秒 的速率匀速补充。线程安全，可在多线程 HTTP
 * 处理中按 key（通常为客户端 IP）限流。详见 §4.8 评论反垃圾。 */
PhilatelistRateLimiter *philatelist_rate_limiter_new(guint capacity,
                                                     gint64 window_usec);

void philatelist_rate_limiter_free(PhilatelistRateLimiter *limiter);

/* 在时刻 now_usec（单调时钟，由调用方注入以便测试与时钟解耦）为 key 申请一次配额。
 * 返回 TRUE 表示放行并消耗一个令牌；返回 FALSE 表示已超出速率。 */
gboolean philatelist_rate_limiter_allow(PhilatelistRateLimiter *limiter,
                                        const gchar *key,
                                        gint64 now_usec);

G_END_DECLS

#endif /* PHILATELIST_RATE_LIMIT_H */
