#include "philatelist/i18n.h"

#include <string.h>

struct PhilatelistI18n {
  GHashTable *locales; /* gchar* locale -> GHashTable<gchar*, gchar*>（键->译文） */
  gchar *default_locale;
};

GQuark
philatelist_i18n_error_quark(void)
{
  return g_quark_from_static_string("philatelist-i18n-error");
}

static GHashTable *
load_locale_messages(const gchar *path)
{
  GKeyFile *key_file = g_key_file_new();
  GHashTable *messages = NULL;
  gchar **keys = NULL;
  gsize n_keys = 0;

  if (!g_key_file_load_from_file(key_file, path, G_KEY_FILE_NONE, NULL)) {
    g_key_file_free(key_file);
    return NULL;
  }

  messages = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, g_free);
  keys = g_key_file_get_keys(key_file, "messages", &n_keys, NULL);
  if (keys != NULL) {
    for (gsize i = 0; i < n_keys; i++) {
      gchar *value = g_key_file_get_value(key_file, "messages", keys[i], NULL);
      if (value != NULL) {
        g_hash_table_insert(messages, g_strdup(keys[i]), value);
      }
    }
    g_strfreev(keys);
  }

  g_key_file_free(key_file);
  return messages;
}

PhilatelistI18n *
philatelist_i18n_new(const gchar *locale_dir, const gchar *default_locale, GError **error)
{
  PhilatelistI18n *i18n;
  GDir *dir;
  const gchar *name;

  g_return_val_if_fail(locale_dir != NULL, NULL);
  g_return_val_if_fail(default_locale != NULL, NULL);

  dir = g_dir_open(locale_dir, 0, error);
  if (dir == NULL) {
    return NULL;
  }

  i18n = g_new0(PhilatelistI18n, 1);
  i18n->default_locale = g_strdup(default_locale);
  i18n->locales = g_hash_table_new_full(g_str_hash, g_str_equal, g_free,
                                        (GDestroyNotify) g_hash_table_destroy);

  while ((name = g_dir_read_name(dir)) != NULL) {
    if (g_str_has_suffix(name, ".ini")) {
      gchar *path = g_build_filename(locale_dir, name, NULL);
      GHashTable *messages = load_locale_messages(path);

      if (messages != NULL) {
        gchar *locale = g_strndup(name, strlen(name) - strlen(".ini"));
        g_hash_table_insert(i18n->locales, locale, messages);
      }
      g_free(path);
    }
  }
  g_dir_close(dir);

  return i18n;
}

void
philatelist_i18n_free(PhilatelistI18n *i18n)
{
  if (i18n == NULL) {
    return;
  }
  if (i18n->locales != NULL) {
    g_hash_table_destroy(i18n->locales);
  }
  g_free(i18n->default_locale);
  g_free(i18n);
}

static const gchar *
lookup_in_locale(PhilatelistI18n *i18n, const gchar *locale, const gchar *key)
{
  GHashTable *messages;

  if (locale == NULL) {
    return NULL;
  }
  messages = g_hash_table_lookup(i18n->locales, locale);
  if (messages == NULL) {
    return NULL;
  }
  return g_hash_table_lookup(messages, key);
}

const gchar *
philatelist_i18n_translate(PhilatelistI18n *i18n, const gchar *locale, const gchar *key)
{
  const gchar *value;

  g_return_val_if_fail(key != NULL, NULL);
  if (i18n == NULL) {
    return key;
  }

  /* 请求语言 → 默认语言 → 键名 的回退链。 */
  value = lookup_in_locale(i18n, locale, key);
  if (value != NULL) {
    return value;
  }
  value = lookup_in_locale(i18n, i18n->default_locale, key);
  if (value != NULL) {
    return value;
  }
  return key;
}

gchar *
philatelist_i18n_negotiate_locale(PhilatelistI18n *i18n, const gchar *accept_language)
{
  gchar **entries = NULL;

  g_return_val_if_fail(i18n != NULL, NULL);

  if (accept_language != NULL) {
    entries = g_strsplit(accept_language, ",", -1);
    for (gint i = 0; entries[i] != NULL; i++) {
      gchar *tag = g_strstrip(g_strdup(entries[i]));
      gchar *semicolon = strchr(tag, ';'); /* 去掉 q 值 */
      gchar *dash;
      gchar *primary;

      if (semicolon != NULL) {
        *semicolon = '\0';
      }
      dash = strchr(tag, '-'); /* 仅取主语言子标签：en-US → en */
      if (dash != NULL) {
        *dash = '\0';
      }
      primary = g_ascii_strdown(g_strstrip(tag), -1);

      if (primary[0] != '\0' && g_hash_table_contains(i18n->locales, primary)) {
        g_free(tag);
        g_strfreev(entries);
        return primary;
      }
      g_free(primary);
      g_free(tag);
    }
    g_strfreev(entries);
  }

  return g_strdup(i18n->default_locale);
}
