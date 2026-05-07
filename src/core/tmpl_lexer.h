#ifndef PHILATELIST_TMPL_LEXER_H
#define PHILATELIST_TMPL_LEXER_H

#include <glib.h>

G_BEGIN_DECLS

typedef enum {
  TMPL_TOKEN_LBRACE,
  TMPL_TOKEN_RBRACE,
  TMPL_TOKEN_COLON,
  TMPL_TOKEN_COMMA,
  TMPL_TOKEN_LANGLE,
  TMPL_TOKEN_RANGLE,
  TMPL_TOKEN_ARROW,
  TMPL_TOKEN_STRING,
  TMPL_TOKEN_IDENT,
  TMPL_TOKEN_DOT,
  TMPL_TOKEN_LBRACKET,
  TMPL_TOKEN_RBRACKET,
  TMPL_TOKEN_LPAREN,
  TMPL_TOKEN_RPAREN,
  TMPL_TOKEN_EOF
} TmplTokenType;

typedef struct {
  TmplTokenType type;
  gchar *text;
  guint line;
  guint col;
} TmplToken;

typedef struct _TmplLexer TmplLexer;

TmplLexer *tmpl_lexer_new(const gchar *input);
void tmpl_lexer_free(TmplLexer *lexer);
TmplToken *tmpl_lexer_next(TmplLexer *lexer);
void tmpl_token_free(TmplToken *tok);
const gchar *tmpl_token_type_name(TmplTokenType type);

G_END_DECLS

#endif
