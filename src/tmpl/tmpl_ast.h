#ifndef PHILATELIST_TMPL_AST_H
#define PHILATELIST_TMPL_AST_H

#include <glib.h>

G_BEGIN_DECLS

typedef enum {
  TMPL_KIND_STR, TMPL_KIND_INT, TMPL_KIND_FLOAT, TMPL_KIND_BOOL,
  TMPL_KIND_BIGINT, TMPL_KIND_LIST, TMPL_KIND_MAP, TMPL_KIND_OPTIONAL,
  TMPL_KIND_OBJECT, TMPL_KIND_FUNC, TMPL_KIND_NUMBER_ANY, TMPL_KIND_TYPE_UNION
} TmplKindTag;

typedef struct _TmplKind {
  TmplKindTag tag;
  union {
    struct { struct _TmplKind *inner; } list_of;
    struct { struct _TmplKind *key; struct _TmplKind *val; } map_of;
    struct { struct _TmplKind *inner; } optional_of;
    struct { GPtrArray *fields; } object_fields;
    struct { GPtrArray *params; struct _TmplKind *ret; } func_sig;
    struct { GPtrArray *members; } type_union;
  };
} TmplKind;

TmplKind *tmpl_kind_new(TmplKindTag t);
void tmpl_kind_free(TmplKind *k);

typedef enum {
  TMPL_AST_TEMPLATE, TMPL_AST_ELEMENT, TMPL_AST_TEXT, TMPL_AST_BLOCK, TMPL_AST_ATTR
} TmplAstNodeType;

typedef struct _TmplAstNode {
  TmplAstNodeType type;
  union {
    struct { GHashTable *decls; GPtrArray *body; } template;
    struct { gchar *tag; gboolean is_void; GPtrArray *attrs; GPtrArray *children; } element;
    struct { gchar *content; } text;
    struct { gchar *name; GPtrArray *attrs; GPtrArray *children; } block;
    struct { gchar *name; gchar *value_expr; } attr;
  };
} TmplAstNode;

typedef struct {
  gchar *name;
  TmplAstNode *attr;
} TmplAttrEntry;

TmplAstNode *tmpl_ast_new(TmplAstNodeType t);
void tmpl_ast_free(TmplAstNode *n);

G_END_DECLS

#endif
