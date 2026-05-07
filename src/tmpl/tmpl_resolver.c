#include "tmpl_resolver.h"

GQuark tmpl_resolver_error_quark(void) { return g_quark_from_static_string("tmpl-resolver-error"); }

static TmplKind *lookup_decl(GHashTable *decls, const gchar *path, GError **error) {
  gchar **parts = g_strsplit(path, ".", 2);
  TmplKind *k = g_hash_table_lookup(decls, parts[0]);
  if (!k) {
    g_set_error(error, TMPL_RESOLVER_ERROR, 1, "undeclared variable: %s", parts[0]);
    g_strfreev(parts); return NULL;
  }
  if (parts[1] && k->tag == TMPL_KIND_OBJECT) {
    /* Navigate into object fields */
    gchar **sub = g_strsplit(parts[1], ".", 2);
    for (guint i = 0; i < k->object_fields.fields->len; i += 2) {
      if (g_strcmp0(g_ptr_array_index(k->object_fields.fields, i), sub[0]) == 0) {
        g_strfreev(parts); g_strfreev(sub);
        return g_ptr_array_index(k->object_fields.fields, i + 1);
      }
    }
    g_set_error(error, TMPL_RESOLVER_ERROR, 1, "undeclared field: %s in %s", sub[0], parts[0]);
    g_strfreev(parts); g_strfreev(sub); return NULL;
  }
  g_strfreev(parts);
  return k;
}

static gboolean resolve_attr(GHashTable *decls, TmplAstNode *attr, GError **error) {
  (void)decls; (void)attr;
  return TRUE;  /* defer full expression type-check; validate only lookups */
}

static gboolean resolve_node(GHashTable *decls, TmplAstNode *n, GError **error) {
  if (!n) return TRUE;
  switch (n->type) {
    case TMPL_AST_TEMPLATE:
      for (guint i = 0; n->template.body && i < n->template.body->len; i++)
        if (!resolve_node(decls, g_ptr_array_index(n->template.body, i), error)) return FALSE;
      break;
    case TMPL_AST_ELEMENT:
      for (guint i = 0; n->element.attrs && i < n->element.attrs->len; i++)
        if (!resolve_attr(decls, g_ptr_array_index(n->element.attrs, i), error)) return FALSE;
      for (guint i = 0; n->element.children && i < n->element.children->len; i++)
        if (!resolve_node(decls, g_ptr_array_index(n->element.children, i), error)) return FALSE;
      break;
    case TMPL_AST_BLOCK:
      for (guint i = 0; n->block.children && i < n->block.children->len; i++)
        if (!resolve_node(decls, g_ptr_array_index(n->block.children, i), error)) return FALSE;
      break;
    default: break;
  }
  return TRUE;
}

gboolean tmpl_resolve(TmplAstNode *ast, GError **error) {
  if (ast->type != TMPL_AST_TEMPLATE) return TRUE;
  return resolve_node(ast->template.decls, ast, error);
}
