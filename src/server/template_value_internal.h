#ifndef PHILATELIST_TEMPLATE_VALUE_INTERNAL_H
#define PHILATELIST_TEMPLATE_VALUE_INTERNAL_H

/*
 * PhilatelistTemplateValue 的内部结构布局。
 *
 * 公开头文件 philatelist/template.h 只暴露不透明类型，调用者无法遍历其内容。
 * 本内部头仅供同库内需要直读结构的服务器层使用（如 render.c 的 ntpl 桥接：
 * tmpl_context_from_legacy 需遍历 legacy 值树将其转换为 tmpl 引擎的
 * GHashTable<TmplValue*> 上下文）。外部代码 NEVER include 本文件。
 */

#include <glib.h>
#include "philatelist/template.h"

typedef enum {
  PHILATELIST_TEMPLATE_VALUE_STRING,
  PHILATELIST_TEMPLATE_VALUE_SAFE_STRING,
  PHILATELIST_TEMPLATE_VALUE_BOOL,
  PHILATELIST_TEMPLATE_VALUE_INT64,
  PHILATELIST_TEMPLATE_VALUE_OBJECT,
  PHILATELIST_TEMPLATE_VALUE_LIST
} PhilatelistTemplateValueType;

struct _PhilatelistTemplateValue {
  PhilatelistTemplateValueType type;
  union {
    gchar *string_value;
    gboolean bool_value;
    gint64 int64_value;
    GHashTable *object_value;  /* key=gchar*, value=PhilatelistTemplateValue* */
    GPtrArray *list_value;     /* 元素为 PhilatelistTemplateValue* */
  } data;
};

#endif
