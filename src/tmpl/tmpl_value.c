#include "tmpl_value.h"

struct _TmplValue {
  TmplValueType type;
  union {
    gchar *s;
    gint64 i;
    gdouble f;
    gboolean b;
    GPtrArray *l;
    GHashTable *m;
  };
};

TmplValue *tmpl_value_new_str(const gchar *v) {
  TmplValue *val = g_new0(TmplValue, 1);
  val->type = TMPL_VAL_STR;
  val->s = g_strdup(v ? v : "");
  return val;
}
TmplValue *tmpl_value_new_int(gint64 v) {
  TmplValue *val = g_new0(TmplValue, 1);
  val->type = TMPL_VAL_INT; val->i = v; return val;
}
TmplValue *tmpl_value_new_float(gdouble v) {
  TmplValue *val = g_new0(TmplValue, 1);
  val->type = TMPL_VAL_FLOAT; val->f = v; return val;
}
TmplValue *tmpl_value_new_bool(gboolean v) {
  TmplValue *val = g_new0(TmplValue, 1);
  val->type = TMPL_VAL_BOOL; val->b = v; return val;
}
TmplValue *tmpl_value_new_bigint(const gchar *decimal) {
  TmplValue *val = g_new0(TmplValue, 1);
  val->type = TMPL_VAL_BIGINT;
  val->s = g_strdup(decimal ? decimal : "0");
  return val;
}
TmplValue *tmpl_value_new_list(void) {
  TmplValue *val = g_new0(TmplValue, 1);
  val->type = TMPL_VAL_LIST;
  val->l = g_ptr_array_new_with_free_func((GDestroyNotify) tmpl_value_free);
  return val;
}
TmplValue *tmpl_value_new_map(void) {
  TmplValue *val = g_new0(TmplValue, 1);
  val->type = TMPL_VAL_MAP;
  val->m = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, (GDestroyNotify) tmpl_value_free);
  return val;
}
TmplValue *tmpl_value_new_null(void) {
  TmplValue *val = g_new0(TmplValue, 1);
  val->type = TMPL_VAL_NULL; return val;
}
void tmpl_value_list_append(TmplValue *list, TmplValue *item) {
  g_return_if_fail(list && list->type == TMPL_VAL_LIST);
  g_ptr_array_add(list->l, item);
}
void tmpl_value_map_set(TmplValue *map, const gchar *key, TmplValue *val) {
  g_return_if_fail(map && map->type == TMPL_VAL_MAP);
  g_hash_table_insert(map->m, g_strdup(key), val);
}
TmplValue *tmpl_value_map_get(const TmplValue *map, const gchar *key) {
  g_return_val_if_fail(map && map->type == TMPL_VAL_MAP, NULL);
  return g_hash_table_lookup(map->m, key);
}
TmplValueType tmpl_value_type(const TmplValue *v) {
  return v ? v->type : TMPL_VAL_NULL;
}
const gchar *tmpl_value_as_str(const TmplValue *v) {
  return (v && (v->type == TMPL_VAL_STR || v->type == TMPL_VAL_BIGINT)) ? v->s : NULL;
}
gint64 tmpl_value_as_int(const TmplValue *v) {
  return (v && v->type == TMPL_VAL_INT) ? v->i : 0;
}
gdouble tmpl_value_as_float(const TmplValue *v) {
  return (v && v->type == TMPL_VAL_FLOAT) ? v->f : 0.0;
}
gboolean tmpl_value_as_bool(const TmplValue *v) {
  return (v && v->type == TMPL_VAL_BOOL) ? v->b : FALSE;
}
guint tmpl_value_list_len(const TmplValue *v) {
  return (v && v->type == TMPL_VAL_LIST && v->l) ? v->l->len : 0;
}
TmplValue *tmpl_value_list_get(const TmplValue *v, guint idx) {
  return (v && v->type == TMPL_VAL_LIST && v->l && idx < v->l->len) ? g_ptr_array_index(v->l, idx) : NULL;
}
void tmpl_value_free(TmplValue *v) {
  if (!v) return;
  switch (v->type) {
    case TMPL_VAL_STR: case TMPL_VAL_BIGINT: g_free(v->s); break;
    case TMPL_VAL_LIST: if (v->l) g_ptr_array_unref(v->l); break;
    case TMPL_VAL_MAP: if (v->m) g_hash_table_unref(v->m); break;
    default: break;
  }
  g_free(v);
}
gchar *tmpl_html_escape(const gchar *input) {
  if (!input) return g_strdup("");
  return g_markup_escape_text(input, -1);
}
