#include <glib.h>

#include "philatelist/rate_limit.h"

#define WINDOW_USEC (G_GINT64_CONSTANT(60) * 1000000) /* 60 秒窗口 */
#define SEC(n) (G_GINT64_CONSTANT(n) * 1000000)

static void
test_rate_limit_allows_burst_up_to_capacity_then_denies(void)
{
  PhilatelistRateLimiter *limiter = philatelist_rate_limiter_new(3, WINDOW_USEC);
  g_assert_nonnull(limiter);

  /* 同一时刻：容量内的前 3 次放行，第 4 次被拒。 */
  g_assert_true(philatelist_rate_limiter_allow(limiter, "1.2.3.4", 0));
  g_assert_true(philatelist_rate_limiter_allow(limiter, "1.2.3.4", 0));
  g_assert_true(philatelist_rate_limiter_allow(limiter, "1.2.3.4", 0));
  g_assert_false(philatelist_rate_limiter_allow(limiter, "1.2.3.4", 0));

  philatelist_rate_limiter_free(limiter);
}

static void
test_rate_limit_keys_are_independent(void)
{
  PhilatelistRateLimiter *limiter = philatelist_rate_limiter_new(1, WINDOW_USEC);

  g_assert_true(philatelist_rate_limiter_allow(limiter, "a", 0));
  g_assert_false(philatelist_rate_limiter_allow(limiter, "a", 0));
  /* 另一个 key 独立计量，互不影响。 */
  g_assert_true(philatelist_rate_limiter_allow(limiter, "b", 0));
  g_assert_false(philatelist_rate_limiter_allow(limiter, "b", 0));

  philatelist_rate_limiter_free(limiter);
}

static void
test_rate_limit_refills_over_time(void)
{
  PhilatelistRateLimiter *limiter = philatelist_rate_limiter_new(3, WINDOW_USEC);

  /* 在 t=0 耗尽。 */
  g_assert_true(philatelist_rate_limiter_allow(limiter, "ip", 0));
  g_assert_true(philatelist_rate_limiter_allow(limiter, "ip", 0));
  g_assert_true(philatelist_rate_limiter_allow(limiter, "ip", 0));
  g_assert_false(philatelist_rate_limiter_allow(limiter, "ip", 0));

  /* 容量 3 / 窗口 60s → 每 20s 补 1 个令牌。 */
  g_assert_false(philatelist_rate_limiter_allow(limiter, "ip", SEC(10))); /* 仅 0.5 令牌 */
  g_assert_true(philatelist_rate_limiter_allow(limiter, "ip", SEC(20)));  /* 累计满 1 令牌 */
  g_assert_false(philatelist_rate_limiter_allow(limiter, "ip", SEC(20))); /* 立即再来：已空 */

  /* 经过远超一个窗口后桶补满（受容量上限钳制），再次容许整批突发。 */
  g_assert_true(philatelist_rate_limiter_allow(limiter, "ip", SEC(200)));
  g_assert_true(philatelist_rate_limiter_allow(limiter, "ip", SEC(200)));
  g_assert_true(philatelist_rate_limiter_allow(limiter, "ip", SEC(200)));
  g_assert_false(philatelist_rate_limiter_allow(limiter, "ip", SEC(200)));

  philatelist_rate_limiter_free(limiter);
}

int
main(int argc, char **argv)
{
  g_test_init(&argc, &argv, NULL);

  g_test_add_func("/rate-limit/allows-burst-up-to-capacity-then-denies",
                  test_rate_limit_allows_burst_up_to_capacity_then_denies);
  g_test_add_func("/rate-limit/keys-are-independent",
                  test_rate_limit_keys_are_independent);
  g_test_add_func("/rate-limit/refills-over-time",
                  test_rate_limit_refills_over_time);

  return g_test_run();
}
