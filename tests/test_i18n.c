#include <glib.h>
#include <glib/gstdio.h>

#include "philatelist/i18n.h"

static gchar *
write_locale_fixture(void)
{
  gchar *dir = g_dir_make_tmp("philatelist-i18n-XXXXXX", NULL);
  gchar *zh = g_build_filename(dir, "zh.ini", NULL);
  gchar *en = g_build_filename(dir, "en.ini", NULL);

  g_file_set_contents(zh,
                      "[messages]\n"
                      "nav.back_to_collection=返回收藏\n"
                      "comment.section=评论\n"
                      "zh.only=仅中文\n",
                      -1, NULL);
  g_file_set_contents(en,
                      "[messages]\n"
                      "nav.back_to_collection=Back to collection\n"
                      "comment.section=Comments\n",
                      -1, NULL);

  g_free(zh);
  g_free(en);
  return dir;
}

static void
remove_locale_fixture(gchar *dir)
{
  gchar *zh = g_build_filename(dir, "zh.ini", NULL);
  gchar *en = g_build_filename(dir, "en.ini", NULL);

  g_remove(zh);
  g_remove(en);
  g_rmdir(dir);
  g_free(zh);
  g_free(en);
  g_free(dir);
}

static void
test_i18n_translates_per_locale(void)
{
  gchar *dir = write_locale_fixture();
  GError *error = NULL;
  PhilatelistI18n *i18n = philatelist_i18n_new(dir, "zh", &error);

  g_assert_no_error(error);
  g_assert_nonnull(i18n);
  g_assert_cmpstr(philatelist_i18n_translate(i18n, "zh", "nav.back_to_collection"), ==, "返回收藏");
  g_assert_cmpstr(philatelist_i18n_translate(i18n, "en", "nav.back_to_collection"), ==, "Back to collection");
  g_assert_cmpstr(philatelist_i18n_translate(i18n, "en", "comment.section"), ==, "Comments");

  philatelist_i18n_free(i18n);
  remove_locale_fixture(dir);
}

static void
test_i18n_falls_back_to_default_then_key(void)
{
  gchar *dir = write_locale_fixture();
  PhilatelistI18n *i18n = philatelist_i18n_new(dir, "zh", NULL);

  g_assert_nonnull(i18n);
  /* en 缺失 zh.only → 回退默认 zh。 */
  g_assert_cmpstr(philatelist_i18n_translate(i18n, "en", "zh.only"), ==, "仅中文");
  /* 任何语言都没有的键 → 原样返回 key。 */
  g_assert_cmpstr(philatelist_i18n_translate(i18n, "zh", "no.such.key"), ==, "no.such.key");
  /* 未知语言 → 回退默认。 */
  g_assert_cmpstr(philatelist_i18n_translate(i18n, "fr", "comment.section"), ==, "评论");

  philatelist_i18n_free(i18n);
  remove_locale_fixture(dir);
}

static void
test_i18n_negotiates_locale_from_accept_language(void)
{
  gchar *dir = write_locale_fixture();
  PhilatelistI18n *i18n = philatelist_i18n_new(dir, "zh", NULL);
  gchar *loc = NULL;

  g_assert_nonnull(i18n);

  loc = philatelist_i18n_negotiate_locale(i18n, "en-US,en;q=0.9,zh;q=0.8");
  g_assert_cmpstr(loc, ==, "en");
  g_free(loc);

  loc = philatelist_i18n_negotiate_locale(i18n, "zh-CN,zh;q=0.9");
  g_assert_cmpstr(loc, ==, "zh");
  g_free(loc);

  /* 无可用匹配 → 默认语言。 */
  loc = philatelist_i18n_negotiate_locale(i18n, "fr-FR,de;q=0.5");
  g_assert_cmpstr(loc, ==, "zh");
  g_free(loc);

  /* 缺失头 → 默认语言。 */
  loc = philatelist_i18n_negotiate_locale(i18n, NULL);
  g_assert_cmpstr(loc, ==, "zh");
  g_free(loc);

  philatelist_i18n_free(i18n);
  remove_locale_fixture(dir);
}

int
main(int argc, char **argv)
{
  g_test_init(&argc, &argv, NULL);

  g_test_add_func("/i18n/translates-per-locale", test_i18n_translates_per_locale);
  g_test_add_func("/i18n/falls-back-to-default-then-key", test_i18n_falls_back_to_default_then_key);
  g_test_add_func("/i18n/negotiates-locale-from-accept-language",
                  test_i18n_negotiates_locale_from_accept_language);

  return g_test_run();
}
