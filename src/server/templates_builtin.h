#ifndef PHILATA_TEMPLATES_BUILTIN_H
#define PHILATA_TEMPLATES_BUILTIN_H

#include <glib.h>

typedef struct {
  const gchar *name;
  const gchar *content;
  gsize size;
  guint64 signature;
} PhilataBuiltinTemplate;

const PhilataBuiltinTemplate *philata_template_builtin_lookup(const gchar *name);

#endif
