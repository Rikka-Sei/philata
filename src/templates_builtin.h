#ifndef PHILATELIST_TEMPLATES_BUILTIN_H
#define PHILATELIST_TEMPLATES_BUILTIN_H

#include <glib.h>

typedef struct {
  const gchar *name;
  const gchar *content;
  gsize size;
  guint64 signature;
} PhilatelistBuiltinTemplate;

const PhilatelistBuiltinTemplate *philatelist_template_builtin_lookup(const gchar *name);

#endif
