#include <glib.h>
#include <glib/gstdio.h>

#include "tmpl_value.h"

static void
test_tmpl_value_str(void)
{
  TmplValue *v = tmpl_value_new_str("hello");
  g_assert_cmpint(tmpl_value_type(v), ==, TMPL_VAL_STR);
  g_assert_cmpstr(tmpl_value_as_str(v), ==, "hello");
  tmpl_value_free(v);
}

static void
test_tmpl_value_int(void)
{
  TmplValue *v = tmpl_value_new_int(42);
  g_assert_cmpint(tmpl_value_type(v), ==, TMPL_VAL_INT);
  g_assert_cmpint(tmpl_value_as_int(v), ==, 42);
  tmpl_value_free(v);
}

static void
test_tmpl_value_float(void)
{
  TmplValue *v = tmpl_value_new_float(3.14);
  g_assert_cmpint(tmpl_value_type(v), ==, TMPL_VAL_FLOAT);
  g_assert_cmpfloat_with_epsilon(tmpl_value_as_float(v), 3.14, 0.001);
  tmpl_value_free(v);
}

static void
test_tmpl_value_bool(void)
{
  TmplValue *v = tmpl_value_new_bool(TRUE);
  g_assert_cmpint(tmpl_value_type(v), ==, TMPL_VAL_BOOL);
  g_assert_true(tmpl_value_as_bool(v));
  tmpl_value_free(v);
}

static void
test_tmpl_value_list(void)
{
  TmplValue *list = tmpl_value_new_list();
  tmpl_value_list_append(list, tmpl_value_new_str("a"));
  tmpl_value_list_append(list, tmpl_value_new_str("b"));
  g_assert_cmpint(tmpl_value_type(list), ==, TMPL_VAL_LIST);
  tmpl_value_free(list);
}

static void
test_tmpl_value_map(void)
{
  TmplValue *m = tmpl_value_new_map();
  tmpl_value_map_set(m, "key", tmpl_value_new_int(99));
  TmplValue *got = tmpl_value_map_get(m, "key");
  g_assert_nonnull(got);
  g_assert_cmpint(tmpl_value_as_int(got), ==, 99);
  g_assert_null(tmpl_value_map_get(m, "nonexistent"));
  tmpl_value_free(m);
}

static void
test_html_escape(void)
{
  gchar *  out = tmpl_html_escape("<script>alert('xss')</script>");
  g_assert_cmpstr(out, ==, "&lt;script&gt;alert(&apos;xss&apos;)&lt;/script&gt;");
  g_free(out);

  out = tmpl_html_escape("hello & world");
  g_assert_cmpstr(out, ==, "hello &amp; world");
  g_free(out);

  out = tmpl_html_escape("\"quoted\"");
  g_assert_cmpstr(out, ==, "&quot;quoted&quot;");
  g_free(out);
}

static void
test_tmpl_value_bigint(void)
{
  TmplValue *v = tmpl_value_new_bigint("12345678901234567890");
  g_assert_cmpint(tmpl_value_type(v), ==, TMPL_VAL_BIGINT);
  g_assert_cmpstr(tmpl_value_as_str(v), ==, "12345678901234567890");
  tmpl_value_free(v);

  v = tmpl_value_new_bigint(NULL);
  g_assert_cmpstr(tmpl_value_as_str(v), ==, "0");
  tmpl_value_free(v);
}

int
main(int argc, char **argv)
{
  g_test_init(&argc, &argv, NULL);
  g_test_add_func("/tmpl/val/str", test_tmpl_value_str);
  g_test_add_func("/tmpl/val/int", test_tmpl_value_int);
  g_test_add_func("/tmpl/val/float", test_tmpl_value_float);
  g_test_add_func("/tmpl/val/bool", test_tmpl_value_bool);
  g_test_add_func("/tmpl/val/bigint", test_tmpl_value_bigint);
  g_test_add_func("/tmpl/val/list", test_tmpl_value_list);
  g_test_add_func("/tmpl/val/map", test_tmpl_value_map);
  g_test_add_func("/tmpl/escape/html", test_html_escape);
  return g_test_run();
}
