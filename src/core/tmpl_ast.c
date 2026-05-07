#include "tmpl_ast.h"

TmplKind *tmpl_kind_new(TmplKindTag t) { TmplKind *k = g_new0(TmplKind, 1); k->tag = t; return k; }
void tmpl_kind_free(TmplKind *k) {
  if (!k) return;
  switch (k->tag) {
    case TMPL_KIND_LIST: tmpl_kind_free(k->list_of.inner); break;
    case TMPL_KIND_MAP: tmpl_kind_free(k->map_of.key); tmpl_kind_free(k->map_of.val); break;
    case TMPL_KIND_OPTIONAL: tmpl_kind_free(k->optional_of.inner); break;
    case TMPL_KIND_OBJECT: if (k->object_fields.fields) g_ptr_array_unref(k->object_fields.fields); break;
    case TMPL_KIND_FUNC: if (k->func_sig.params) g_ptr_array_unref(k->func_sig.params); tmpl_kind_free(k->func_sig.ret); break;
    case TMPL_KIND_TYPE_UNION: if (k->type_union.members) g_ptr_array_unref(k->type_union.members); break;
    default: break;
  }
  g_free(k);
}

TmplAstNode *tmpl_ast_new(TmplAstNodeType t) { TmplAstNode *n = g_new0(TmplAstNode, 1); n->type = t; return n; }

void tmpl_ast_free(TmplAstNode *n) {
  if (!n) return;
  switch (n->type) {
    case TMPL_AST_TEMPLATE:
      if (n->template.decls) g_hash_table_unref(n->template.decls);
      if (n->template.body) { for (guint i=0;i<n->template.body->len;i++) tmpl_ast_free(g_ptr_array_index(n->template.body,i)); g_ptr_array_unref(n->template.body); }
      break;
    case TMPL_AST_ELEMENT:
      g_free(n->element.tag);
      if (n->element.attrs) { for (guint i=0;i<n->element.attrs->len;i++) tmpl_ast_free(g_ptr_array_index(n->element.attrs,i)); g_ptr_array_unref(n->element.attrs); }
      if (n->element.children) { for (guint i=0;i<n->element.children->len;i++) tmpl_ast_free(g_ptr_array_index(n->element.children,i)); g_ptr_array_unref(n->element.children); }
      break;
    case TMPL_AST_TEXT: g_free(n->text.content); break;
    case TMPL_AST_BLOCK:
      g_free(n->block.name);
      if (n->block.attrs) { for (guint i=0;i<n->block.attrs->len;i++) tmpl_ast_free(g_ptr_array_index(n->block.attrs,i)); g_ptr_array_unref(n->block.attrs); }
      if (n->block.children) { for (guint i=0;i<n->block.children->len;i++) tmpl_ast_free(g_ptr_array_index(n->block.children,i)); g_ptr_array_unref(n->block.children); }
      break;
    case TMPL_AST_ATTR: g_free(n->attr.name); g_free(n->attr.value_expr); break;
  }
  g_free(n);
}
