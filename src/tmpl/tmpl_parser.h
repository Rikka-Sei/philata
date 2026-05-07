#ifndef PHILATELIST_TMPL_PARSER_H
#define PHILATELIST_TMPL_PARSER_H

#include <glib.h>
#include "tmpl_ast.h"

G_BEGIN_DECLS

#define TMPL_PARSER_ERROR tmpl_parser_error_quark()
GQuark tmpl_parser_error_quark(void);
TmplAstNode *tmpl_parse(const gchar *input, GError **error);

G_END_DECLS
#endif
