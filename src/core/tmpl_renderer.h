#ifndef PHILATELIST_TMPL_RENDERER_H
#define PHILATELIST_TMPL_RENDERER_H

#include <glib.h>
#include "tmpl_ast.h"
#include "tmpl_value.h"

G_BEGIN_DECLS

typedef gchar *(*TmplBlockRenderFn)(const TmplAstNode *block, GHashTable *ctx, GError **error);

typedef struct {
  const gchar *name;
  TmplBlockRenderFn render;
} TmplBlockProvider;

gchar *tmpl_render(const TmplAstNode *ast, GHashTable *ctx, GPtrArray *providers, GError **error);

G_END_DECLS
#endif
