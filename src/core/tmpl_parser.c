#include "tmpl_parser.h"
#include "tmpl_lexer.h"

GQuark tmpl_parser_error_quark(void) { return g_quark_from_static_string("tmpl-parser-error"); }

typedef struct {
  TmplLexer *lexer;
  TmplToken *cur;
} TmplParser;

static void parser_free(TmplParser *p) { tmpl_token_free(p->cur); tmpl_lexer_free(p->lexer); g_free(p); }

static TmplToken *advance(TmplParser *p) { tmpl_token_free(p->cur); p->cur = tmpl_lexer_next(p->lexer); return p->cur; }

static gboolean expect(TmplParser *p, TmplTokenType t, GError **error) {
  if (p->cur->type != t) {
    g_set_error(error, TMPL_PARSER_ERROR, 1, "line %u: expected %s, got %s",
                p->cur->line, tmpl_token_type_name(t), tmpl_token_type_name(p->cur->type));
    return FALSE;
  }
  advance(p); return TRUE;
}

static TmplKind *parse_kind(TmplParser *p, GError **error);

static TmplKind *parse_kind_base(TmplParser *p, GError **error) {
  if (p->cur->type == TMPL_TOKEN_IDENT) {
    const gchar *n = p->cur->text;
    advance(p);
    if (g_strcmp0(n, "str") == 0) return tmpl_kind_new(TMPL_KIND_STR);
    if (g_strcmp0(n, "int") == 0) return tmpl_kind_new(TMPL_KIND_INT);
    if (g_strcmp0(n, "float") == 0) return tmpl_kind_new(TMPL_KIND_FLOAT);
    if (g_strcmp0(n, "bool") == 0) return tmpl_kind_new(TMPL_KIND_BOOL);
    if (g_strcmp0(n, "bigint") == 0) return tmpl_kind_new(TMPL_KIND_BIGINT);
    if (g_strcmp0(n, "number") == 0) {
      if (p->cur->type == TMPL_TOKEN_LANGLE) {
        advance(p);
        if (p->cur->type == TMPL_TOKEN_IDENT && g_strcmp0(p->cur->text, "any") == 0) { advance(p); if (!expect(p, TMPL_TOKEN_RANGLE, error)) return NULL; return tmpl_kind_new(TMPL_KIND_NUMBER_ANY); }
      }
      return tmpl_kind_new(TMPL_KIND_NUMBER_ANY);
    }
    if (g_strcmp0(n, "list") == 0) {
      if (!expect(p, TMPL_TOKEN_LANGLE, error)) return NULL;
      TmplKind *inner = parse_kind(p, error); if (!inner) return NULL;
      if (!expect(p, TMPL_TOKEN_RANGLE, error)) { tmpl_kind_free(inner); return NULL; }
      TmplKind *k = tmpl_kind_new(TMPL_KIND_LIST); k->list_of.inner = inner; return k;
    }
    if (g_strcmp0(n, "map") == 0) {
      if (!expect(p, TMPL_TOKEN_LANGLE, error)) return NULL;
      TmplKind *key = parse_kind(p, error); if (!key) return NULL;
      if (!expect(p, TMPL_TOKEN_COMMA, error)) { tmpl_kind_free(key); return NULL; }
      TmplKind *val = parse_kind(p, error); if (!val) { tmpl_kind_free(key); return NULL; }
      if (!expect(p, TMPL_TOKEN_RANGLE, error)) { tmpl_kind_free(key); tmpl_kind_free(val); return NULL; }
      TmplKind *k = tmpl_kind_new(TMPL_KIND_MAP); k->map_of.key = key; k->map_of.val = val; return k;
    }
    if (g_strcmp0(n, "optional") == 0) {
      if (!expect(p, TMPL_TOKEN_LANGLE, error)) return NULL;
      TmplKind *inner = parse_kind(p, error); if (!inner) return NULL;
      if (!expect(p, TMPL_TOKEN_RANGLE, error)) { tmpl_kind_free(inner); return NULL; }
      TmplKind *k = tmpl_kind_new(TMPL_KIND_OPTIONAL); k->optional_of.inner = inner; return k;
    }
    if (g_strcmp0(n, "type") == 0) {
      if (!expect(p, TMPL_TOKEN_LANGLE, error)) return NULL;
      TmplKind *k = tmpl_kind_new(TMPL_KIND_TYPE_UNION); k->type_union.members = g_ptr_array_new_with_free_func((GDestroyNotify)tmpl_kind_free);
      do {
        TmplKind *m = parse_kind(p, error); if (!m) { tmpl_kind_free(k); return NULL; }
        g_ptr_array_add(k->type_union.members, m);
        if (p->cur->type == TMPL_TOKEN_COMMA) advance(p); else break;
      } while (1);
      if (!expect(p, TMPL_TOKEN_RANGLE, error)) { tmpl_kind_free(k); return NULL; }
      return k;
    }
  }
  if (p->cur->type == TMPL_TOKEN_LANGLE) {
    advance(p);
    TmplKind *k = tmpl_kind_new(TMPL_KIND_FUNC); k->func_sig.params = g_ptr_array_new_with_free_func((GDestroyNotify)tmpl_kind_free);
    do {
      TmplKind *param = parse_kind(p, error); if (!param) { tmpl_kind_free(k); return NULL; }
      g_ptr_array_add(k->func_sig.params, param);
      if (p->cur->type == TMPL_TOKEN_COMMA) advance(p); else break;
    } while (1);
    if (!expect(p, TMPL_TOKEN_RANGLE, error)) { tmpl_kind_free(k); return NULL; }
    if (!expect(p, TMPL_TOKEN_ARROW, error)) { tmpl_kind_free(k); return NULL; }
    if (!expect(p, TMPL_TOKEN_LANGLE, error)) { tmpl_kind_free(k); return NULL; }
    k->func_sig.ret = parse_kind(p, error); if (!k->func_sig.ret) { tmpl_kind_free(k); return NULL; }
    if (!expect(p, TMPL_TOKEN_RANGLE, error)) { tmpl_kind_free(k); return NULL; }
    return k;
  }
  if (p->cur->type == TMPL_TOKEN_LBRACE) {
    advance(p);
    TmplKind *k = tmpl_kind_new(TMPL_KIND_OBJECT); k->object_fields.fields = g_ptr_array_new_with_free_func(g_free);
    while (p->cur->type != TMPL_TOKEN_RBRACE && p->cur->type != TMPL_TOKEN_EOF) {
      if (p->cur->type != TMPL_TOKEN_IDENT) { tmpl_kind_free(k); g_set_error(error, TMPL_PARSER_ERROR, 1, "line %u: expected field name", p->cur->line); return NULL; }
      g_ptr_array_add(k->object_fields.fields, g_strdup(p->cur->text)); advance(p);
      if (!expect(p, TMPL_TOKEN_COLON, error)) { tmpl_kind_free(k); return NULL; }
      TmplKind *ft = parse_kind(p, error); if (!ft) { tmpl_kind_free(k); return NULL; }
      g_ptr_array_add(k->object_fields.fields, ft);
      if (p->cur->type == TMPL_TOKEN_COMMA) advance(p);
    }
    if (!expect(p, TMPL_TOKEN_RBRACE, error)) { tmpl_kind_free(k); return NULL; }
    return k;
  }
  g_set_error(error, TMPL_PARSER_ERROR, 1, "line %u: unexpected token %s", p->cur->line, tmpl_token_type_name(p->cur->type));
  return NULL;
}

static TmplKind *parse_kind(TmplParser *p, GError **error) { return parse_kind_base(p, error); }

static TmplAstNode *parse_element_or_text(TmplParser *p, GError **error);

static TmplAstNode *parse_body(TmplParser *p, GError **error) {
  GPtrArray *children = g_ptr_array_new_with_free_func((GDestroyNotify)tmpl_ast_free);
  while (p->cur->type != TMPL_TOKEN_RBRACE && p->cur->type != TMPL_TOKEN_EOF) {
    TmplAstNode *child = parse_element_or_text(p, error);
    if (!child) { g_ptr_array_unref(children); return NULL; }
    if (child->type == TMPL_AST_TEXT && child->text.content && g_strcmp0(child->text.content, "") == 0) { tmpl_ast_free(child); continue; }
    g_ptr_array_add(children, child);
  }
  TmplAstNode *body = g_new0(TmplAstNode, 1);
  body->type = TMPL_AST_TEMPLATE;
  body->template.body = children;
  return body;
}

static gboolean is_void_element(const gchar *tag) {
  const gchar *voids[] = {"br","hr","img","input","meta","link","area","base","col","embed","source","track","wbr", NULL};
  for (int i = 0; voids[i]; i++) if (g_strcmp0(tag, voids[i]) == 0) return TRUE;
  return FALSE;
}

static TmplAstNode *parse_element_or_text(TmplParser *p, GError **error) {
  if (p->cur->type == TMPL_TOKEN_LANGLE || (p->cur->type == TMPL_TOKEN_IDENT && p->cur->text && (g_ascii_isalpha(p->cur->text[0]) || p->cur->text[0] == '_'))) {
    /* check for tmpl:xxx */
    gboolean is_tmpl_block = FALSE;
    if (p->cur->type == TMPL_TOKEN_IDENT && g_str_has_prefix(p->cur->text, "tmpl:")) {
      is_tmpl_block = TRUE;
    }
    if (is_tmpl_block || p->cur->type == TMPL_TOKEN_LANGLE) {
      gchar *tag = NULL;
      if (p->cur->type == TMPL_TOKEN_IDENT) { tag = g_strdup(p->cur->text); advance(p); }
      else { advance(p); if (p->cur->type != TMPL_TOKEN_IDENT) { g_set_error(error, TMPL_PARSER_ERROR, 1, "line %u: expected tag name", p->cur->line); return NULL; } tag = g_strdup(p->cur->text); advance(p); if (!expect(p, TMPL_TOKEN_RANGLE, error)) { g_free(tag); return NULL; } }

      GPtrArray *attrs = g_ptr_array_new_with_free_func((GDestroyNotify)tmpl_ast_free);
      if (p->cur->type == TMPL_TOKEN_LANGLE) {
        advance(p);
        while (p->cur->type != TMPL_TOKEN_RANGLE && p->cur->type != TMPL_TOKEN_EOF) {
          if (p->cur->type != TMPL_TOKEN_IDENT) { g_set_error(error, TMPL_PARSER_ERROR, 1, "line %u: expected attr name", p->cur->line); g_free(tag); g_ptr_array_unref(attrs); return NULL; }
          TmplAstNode *attr = tmpl_ast_new(TMPL_AST_ATTR);
          attr->attr.name = g_strdup(p->cur->text); advance(p);
          if (!expect(p, TMPL_TOKEN_COLON, error)) { tmpl_ast_free(attr); g_free(tag); g_ptr_array_unref(attrs); return NULL; }
          /* parse value expression (just capture tokens until , or >) */
          GString *val = g_string_new(NULL);
          while (p->cur->type != TMPL_TOKEN_COMMA && p->cur->type != TMPL_TOKEN_RANGLE && p->cur->type != TMPL_TOKEN_EOF) {
            if (p->cur->type == TMPL_TOKEN_STRING) g_string_append_printf(val, "\"%s\"", p->cur->text);
            else g_string_append(val, p->cur->text ? p->cur->text : tmpl_token_type_name(p->cur->type));
            advance(p);
          }
          attr->attr.value_expr = g_string_free(val, FALSE);
          g_ptr_array_add(attrs, attr);
          if (p->cur->type == TMPL_TOKEN_COMMA) advance(p);
        }
        if (!expect(p, TMPL_TOKEN_RANGLE, error)) { g_free(tag); g_ptr_array_unref(attrs); return NULL; }
      }

      if (is_tmpl_block) {
        TmplAstNode *block = tmpl_ast_new(TMPL_AST_BLOCK);
        block->block.name = tag;
        block->block.attrs = attrs;
        if (p->cur->type == TMPL_TOKEN_LBRACE) {
          advance(p);
          block->block.children = g_ptr_array_new_with_free_func((GDestroyNotify)tmpl_ast_free);
          while (p->cur->type != TMPL_TOKEN_RBRACE && p->cur->type != TMPL_TOKEN_EOF) {
            TmplAstNode *c = parse_element_or_text(p, error);
            if (!c) { tmpl_ast_free(block); return NULL; }
            g_ptr_array_add(block->block.children, c);
          }
          if (!expect(p, TMPL_TOKEN_RBRACE, error)) { tmpl_ast_free(block); return NULL; }
        }
        return block;
      }

      gboolean is_void = is_void_element(tag);
      TmplAstNode *el = tmpl_ast_new(TMPL_AST_ELEMENT);
      el->element.tag = tag;
      el->element.is_void = is_void;
      el->element.attrs = attrs;

      if (!is_void) {
        if (p->cur->type == TMPL_TOKEN_LBRACE) {
          advance(p);
          el->element.children = g_ptr_array_new_with_free_func((GDestroyNotify)tmpl_ast_free);
          while (p->cur->type != TMPL_TOKEN_RBRACE && p->cur->type != TMPL_TOKEN_EOF) {
            TmplAstNode *c = parse_element_or_text(p, error);
            if (!c) { tmpl_ast_free(el); return NULL; }
            g_ptr_array_add(el->element.children, c);
          }
          if (!expect(p, TMPL_TOKEN_RBRACE, error)) { tmpl_ast_free(el); return NULL; }
        }
      }
      return el;
    }
  }

  GString *txt = g_string_new(NULL);
  while (p->cur->type != TMPL_TOKEN_RBRACE && p->cur->type != TMPL_TOKEN_LANGLE && p->cur->type != TMPL_TOKEN_EOF &&
         !(p->cur->type == TMPL_TOKEN_IDENT && (g_ascii_isalpha(p->cur->text[0]) || g_str_has_prefix(p->cur->text, "tmpl:")))) {
    g_string_append(txt, p->cur->text ? p->cur->text : tmpl_token_type_name(p->cur->type));
    advance(p);
  }
  TmplAstNode *n = tmpl_ast_new(TMPL_AST_TEXT);
  n->text.content = g_string_free(txt, FALSE);
  return n;
}

TmplAstNode *tmpl_parse(const gchar *input, GError **error) {
  TmplParser *p = g_new0(TmplParser, 1);
  p->lexer = tmpl_lexer_new(input);
  p->cur = tmpl_lexer_next(p->lexer);

  TmplAstNode *root = tmpl_ast_new(TMPL_AST_TEMPLATE);
  root->template.decls = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, (GDestroyNotify)tmpl_kind_free);

  if (!expect(p, TMPL_TOKEN_LBRACE, error)) { tmpl_ast_free(root); parser_free(p); return NULL; }

  while (p->cur->type == TMPL_TOKEN_IDENT) {
    gchar *name = g_strdup(p->cur->text); advance(p);
    if (!expect(p, TMPL_TOKEN_COLON, error)) { g_free(name); tmpl_ast_free(root); parser_free(p); return NULL; }
    TmplKind *k = parse_kind(p, error);
    if (!k) { g_free(name); tmpl_ast_free(root); parser_free(p); return NULL; }
    g_hash_table_insert(root->template.decls, name, k);
    if (p->cur->type == TMPL_TOKEN_COMMA) advance(p);
  }

  if (!expect(p, TMPL_TOKEN_RBRACE, error)) { tmpl_ast_free(root); parser_free(p); return NULL; }
  if (!expect(p, TMPL_TOKEN_COLON, error)) { tmpl_ast_free(root); parser_free(p); return NULL; }
  if (!expect(p, TMPL_TOKEN_LBRACE, error)) { tmpl_ast_free(root); parser_free(p); return NULL; }

  TmplAstNode *body = parse_body(p, error);
  if (!body) { tmpl_ast_free(root); parser_free(p); return NULL; }
  if (body->template.body) {
    root->template.body = body->template.body;
    g_free(body);
  }

  parser_free(p);
  return root;
}
