#ifndef PHILATELIST_TEMPLATE_H
#define PHILATELIST_TEMPLATE_H

#include <glib.h>

G_BEGIN_DECLS

#define PHILATELIST_TEMPLATE_ERROR philatelist_template_error_quark()

typedef struct _PhilatelistTemplateEngine PhilatelistTemplateEngine;
typedef struct _PhilatelistTemplateValue PhilatelistTemplateValue;

typedef enum {
  PHILATELIST_TEMPLATE_ERROR_INVALID_NAME,
  PHILATELIST_TEMPLATE_ERROR_NOT_FOUND,
  PHILATELIST_TEMPLATE_ERROR_PARSE,
  PHILATELIST_TEMPLATE_ERROR_RENDER,
  PHILATELIST_TEMPLATE_ERROR_IO
} PhilatelistTemplateError;

typedef enum {
  PHILATELIST_TEMPLATE_ESCAPE_HTML,
  PHILATELIST_TEMPLATE_ESCAPE_GEMTEXT,
  PHILATELIST_TEMPLATE_ESCAPE_NONE
} PhilatelistTemplateEscapeMode;

typedef struct {
  gchar *user_override_dir;
  GPtrArray *system_dirs;
  gboolean prefer_embedded;
  gboolean compiled_cache_enabled;
  gboolean render_cache_enabled;
  guint render_cache_entries;
  guint render_cache_ttl_sec;
} PhilatelistTemplateConfig;

GQuark philatelist_template_error_quark(void);

void philatelist_template_config_init_defaults(PhilatelistTemplateConfig *config);
void philatelist_template_config_clear(PhilatelistTemplateConfig *config);

PhilatelistTemplateEngine *philatelist_template_engine_new(const PhilatelistTemplateConfig *config,
                                                           GError **error);
void philatelist_template_engine_free(PhilatelistTemplateEngine *engine);

PhilatelistTemplateValue *philatelist_template_value_new_object(void);
PhilatelistTemplateValue *philatelist_template_value_new_list(void);
PhilatelistTemplateValue *philatelist_template_value_new_string(const gchar *value);
PhilatelistTemplateValue *philatelist_template_value_new_safe_string(const gchar *value);
PhilatelistTemplateValue *philatelist_template_value_new_bool(gboolean value);
PhilatelistTemplateValue *philatelist_template_value_new_int64(gint64 value);

void philatelist_template_value_object_set_take(PhilatelistTemplateValue *object_value,
                                                const gchar *key,
                                                PhilatelistTemplateValue *child_value);
void philatelist_template_value_list_append_take(PhilatelistTemplateValue *list_value,
                                                 PhilatelistTemplateValue *child_value);
void philatelist_template_value_free(PhilatelistTemplateValue *value);

gchar *philatelist_template_engine_render(PhilatelistTemplateEngine *engine,
                                          const gchar *template_name,
                                          const PhilatelistTemplateValue *context,
                                          const gchar *cache_key,
                                          PhilatelistTemplateEscapeMode escape_mode,
                                          GError **error);

G_END_DECLS

#endif
