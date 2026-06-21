#ifndef PHILATA_TEMPLATE_H
#define PHILATA_TEMPLATE_H

#include <glib.h>

G_BEGIN_DECLS

#define PHILATA_TEMPLATE_ERROR philata_template_error_quark()

typedef struct _PhilataTemplateEngine PhilataTemplateEngine;
typedef struct _PhilataTemplateValue PhilataTemplateValue;

typedef enum {
  PHILATA_TEMPLATE_ERROR_INVALID_NAME,
  PHILATA_TEMPLATE_ERROR_NOT_FOUND,
  PHILATA_TEMPLATE_ERROR_PARSE,
  PHILATA_TEMPLATE_ERROR_RENDER,
  PHILATA_TEMPLATE_ERROR_IO
} PhilataTemplateError;

typedef enum {
  PHILATA_TEMPLATE_ESCAPE_HTML,
  PHILATA_TEMPLATE_ESCAPE_GEMTEXT,
  PHILATA_TEMPLATE_ESCAPE_NONE
} PhilataTemplateEscapeMode;

typedef struct {
  gchar *user_override_dir;
  GPtrArray *system_dirs;
  gboolean prefer_embedded;
  gboolean compiled_cache_enabled;
  gboolean render_cache_enabled;
  guint render_cache_entries;
  guint render_cache_ttl_sec;
} PhilataTemplateConfig;

GQuark philata_template_error_quark(void);

void philata_template_config_init_defaults(PhilataTemplateConfig *config);
void philata_template_config_clear(PhilataTemplateConfig *config);

PhilataTemplateEngine *philata_template_engine_new(const PhilataTemplateConfig *config,
                                                           GError **error);
void philata_template_engine_free(PhilataTemplateEngine *engine);

PhilataTemplateValue *philata_template_value_new_object(void);
PhilataTemplateValue *philata_template_value_new_list(void);
PhilataTemplateValue *philata_template_value_new_string(const gchar *value);
PhilataTemplateValue *philata_template_value_new_safe_string(const gchar *value);
PhilataTemplateValue *philata_template_value_new_bool(gboolean value);
PhilataTemplateValue *philata_template_value_new_int64(gint64 value);

void philata_template_value_object_set_take(PhilataTemplateValue *object_value,
                                                const gchar *key,
                                                PhilataTemplateValue *child_value);
void philata_template_value_list_append_take(PhilataTemplateValue *list_value,
                                                 PhilataTemplateValue *child_value);
void philata_template_value_free(PhilataTemplateValue *value);

gchar *philata_template_engine_render(PhilataTemplateEngine *engine,
                                          const gchar *template_name,
                                          const PhilataTemplateValue *context,
                                          const gchar *cache_key,
                                          PhilataTemplateEscapeMode escape_mode,
                                          GError **error);

G_END_DECLS

#endif
