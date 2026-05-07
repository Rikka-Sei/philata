#ifndef PHILATELIST_TMPL_RESOLVER_H
#define PHILATELIST_TMPL_RESOLVER_H

#include <glib.h>
#include "tmpl_ast.h"

G_BEGIN_DECLS

#define TMPL_RESOLVER_ERROR tmpl_resolver_error_quark()
GQuark tmpl_resolver_error_quark(void);
gboolean tmpl_resolve(TmplAstNode *ast, GError **error);

G_END_DECLS
#endif
