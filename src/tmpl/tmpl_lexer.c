#include "tmpl_lexer.h"

struct _TmplLexer {
  const gchar *input;
  const gchar *pos;
  guint line;
  guint col;
};

TmplLexer *tmpl_lexer_new(const gchar *input) {
  TmplLexer *l = g_new0(TmplLexer, 1);
  l->input = input;
  l->pos = input;
  l->line = 1;
  l->col = 1;
  return l;
}

void tmpl_lexer_free(TmplLexer *l) { g_free(l); }

void tmpl_token_free(TmplToken *t) { if (t) { g_free(t->text); g_free(t); } }

static TmplToken *make_token(TmplTokenType type, const gchar *text, guint line, guint col) {
  TmplToken *t = g_new0(TmplToken, 1);
  t->type = type; t->text = g_strdup(text ? text : ""); t->line = line; t->col = col;
  return t;
}

static void skip_ws(TmplLexer *l) {
  while (*l->pos == ' ' || *l->pos == '\t' || *l->pos == '\n' || *l->pos == '\r') {
    if (*l->pos == '\n') { l->line++; l->col = 0; }
    l->pos++; l->col++;
  }
}

static TmplToken *read_string(TmplLexer *l) {
  g_assert(*l->pos == '"'); l->pos++; l->col++;
  GString *s = g_string_new(NULL);
  while (*l->pos && *l->pos != '"') {
    if (*l->pos == '\\') { l->pos++; l->col++; }
    g_string_append_c(s, *l->pos); l->pos++; l->col++;
  }
  if (*l->pos == '"') { l->pos++; l->col++; }
  TmplToken *t = make_token(TMPL_TOKEN_STRING, s->str, l->line, l->col);
  g_string_free(s, TRUE);
  return t;
}

static TmplToken *read_ident(TmplLexer *l) {
  GString *s = g_string_new(NULL);
  while (*l->pos && (g_ascii_isalnum(*l->pos) || *l->pos == '_' || *l->pos == '.'))
    { g_string_append_c(s, *l->pos); l->pos++; l->col++; }
  return make_token(TMPL_TOKEN_IDENT, s->str, l->line, l->col);
}

TmplToken *tmpl_lexer_next(TmplLexer *l) {
  skip_ws(l);
  if (!*l->pos) return make_token(TMPL_TOKEN_EOF, NULL, l->line, l->col);

  if (*l->pos == '-' && *(l->pos+1) == '>') { l->pos += 2; l->col += 2; return make_token(TMPL_TOKEN_ARROW, NULL, l->line, l->col); }
  if (*l->pos == '"') return read_string(l);

  switch (*l->pos) {
    case '{': l->pos++; l->col++; return make_token(TMPL_TOKEN_LBRACE, NULL, l->line, l->col);
    case '}': l->pos++; l->col++; return make_token(TMPL_TOKEN_RBRACE, NULL, l->line, l->col);
    case ':': l->pos++; l->col++; return make_token(TMPL_TOKEN_COLON, NULL, l->line, l->col);
    case ',': l->pos++; l->col++; return make_token(TMPL_TOKEN_COMMA, NULL, l->line, l->col);
    case '<': l->pos++; l->col++; return make_token(TMPL_TOKEN_LANGLE, NULL, l->line, l->col);
    case '>': l->pos++; l->col++; return make_token(TMPL_TOKEN_RANGLE, NULL, l->line, l->col);
    case '.': l->pos++; l->col++; return make_token(TMPL_TOKEN_DOT, NULL, l->line, l->col);
    case '[': l->pos++; l->col++; return make_token(TMPL_TOKEN_LBRACKET, NULL, l->line, l->col);
    case ']': l->pos++; l->col++; return make_token(TMPL_TOKEN_RBRACKET, NULL, l->line, l->col);
    case '(': l->pos++; l->col++; return make_token(TMPL_TOKEN_LPAREN, NULL, l->line, l->col);
    case ')': l->pos++; l->col++; return make_token(TMPL_TOKEN_RPAREN, NULL, l->line, l->col);
  }

  if (g_ascii_isalpha(*l->pos) || *l->pos == '_') return read_ident(l);

  l->pos++; l->col++;
  return make_token(TMPL_TOKEN_EOF, NULL, l->line, l->col);
}

const gchar *tmpl_token_type_name(TmplTokenType t) {
  switch (t) {
    case TMPL_TOKEN_LBRACE: return "{"; case TMPL_TOKEN_RBRACE: return "}";
    case TMPL_TOKEN_COLON: return ":"; case TMPL_TOKEN_COMMA: return ",";
    case TMPL_TOKEN_LANGLE: return "<"; case TMPL_TOKEN_RANGLE: return ">";
    case TMPL_TOKEN_ARROW: return "->"; case TMPL_TOKEN_STRING: return "STRING";
    case TMPL_TOKEN_IDENT: return "IDENT"; case TMPL_TOKEN_DOT: return ".";
    case TMPL_TOKEN_LBRACKET: return "["; case TMPL_TOKEN_RBRACKET: return "]";
    case TMPL_TOKEN_LPAREN: return "("; case TMPL_TOKEN_RPAREN: return ")";
    case TMPL_TOKEN_EOF: return "EOF"; default: return "?";
  }
}
