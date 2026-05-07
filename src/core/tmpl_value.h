#ifndef PHILATELIST_TMPL_VALUE_H
#define PHILATELIST_TMPL_VALUE_H

#include <glib.h>

G_BEGIN_DECLS

typedef enum {
  TMPL_VAL_NULL,
  TMPL_VAL_STR,
  TMPL_VAL_INT,
  TMPL_VAL_FLOAT,
  TMPL_VAL_BOOL,
  TMPL_VAL_BIGINT,    /* 任意精度整数，内部以十进制字符串存储 */
  TMPL_VAL_LIST,
  TMPL_VAL_MAP,
  TMPL_VAL_FUNC
} TmplValueType;

typedef struct _TmplValue TmplValue;

TmplValue *tmpl_value_new_str(const gchar *value);
TmplValue *tmpl_value_new_int(gint64 value);
TmplValue *tmpl_value_new_float(gdouble value);
TmplValue *tmpl_value_new_bool(gboolean value);
TmplValue *tmpl_value_new_bigint(const gchar *decimal);
TmplValue *tmpl_value_new_list(void);
TmplValue *tmpl_value_new_map(void);
TmplValue *tmpl_value_new_null(void);

void tmpl_value_list_append(TmplValue *list, TmplValue *item);
void tmpl_value_map_set(TmplValue *map, const gchar *key, TmplValue *val);
TmplValue *tmpl_value_map_get(const TmplValue *map, const gchar *key);

TmplValueType tmpl_value_type(const TmplValue *v);
const gchar *tmpl_value_as_str(const TmplValue *v);
gint64 tmpl_value_as_int(const TmplValue *v);
gdouble tmpl_value_as_float(const TmplValue *v);
gboolean tmpl_value_as_bool(const TmplValue *v);

guint tmpl_value_list_len(const TmplValue *v);
TmplValue *tmpl_value_list_get(const TmplValue *v, guint idx);

void tmpl_value_free(TmplValue *v);

gchar *tmpl_html_escape(const gchar *input);

G_END_DECLS

#endif
