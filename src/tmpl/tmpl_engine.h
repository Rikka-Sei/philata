#ifndef PHILATELIST_TMPL_ENGINE_H
#define PHILATELIST_TMPL_ENGINE_H

#include <glib.h>
#include "tmpl_ast.h"
#include "tmpl_renderer.h"
#include "tmpl_value.h"

G_BEGIN_DECLS

#define TMPL_ENGINE_ERROR tmpl_engine_error_quark()
GQuark tmpl_engine_error_quark(void);

typedef struct _TmplEngine TmplEngine;

TmplEngine *tmpl_engine_new(GError **error);
void tmpl_engine_free(TmplEngine *e);
gboolean tmpl_engine_register_block(TmplEngine *e, const TmplBlockProvider *p);
gboolean tmpl_engine_load(TmplEngine *e, const gchar *name, const gchar *source, GError **error);
gboolean tmpl_engine_load_file(TmplEngine *e, const gchar *name, const gchar *path, GError **error);
gchar *tmpl_engine_render(TmplEngine *e, const gchar *name, GHashTable *ctx, GError **error);

G_END_DECLS
#endif
