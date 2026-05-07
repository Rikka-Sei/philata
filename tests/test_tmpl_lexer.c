#include <glib.h>
#include "tmpl_lexer.h"

static void test_lexer_simple(void) {
  TmplLexer *l = tmpl_lexer_new("{ title: str }:{}");
  TmplToken *t;

  t = tmpl_lexer_next(l); g_assert_cmpint(t->type, ==, TMPL_TOKEN_LBRACE); tmpl_token_free(t);
  t = tmpl_lexer_next(l); g_assert_cmpint(t->type, ==, TMPL_TOKEN_IDENT); g_assert_cmpstr(t->text, ==, "title"); tmpl_token_free(t);
  t = tmpl_lexer_next(l); g_assert_cmpint(t->type, ==, TMPL_TOKEN_COLON); tmpl_token_free(t);
  t = tmpl_lexer_next(l); g_assert_cmpint(t->type, ==, TMPL_TOKEN_IDENT); g_assert_cmpstr(t->text, ==, "str"); tmpl_token_free(t);
  t = tmpl_lexer_next(l); g_assert_cmpint(t->type, ==, TMPL_TOKEN_RBRACE); tmpl_token_free(t);
  t = tmpl_lexer_next(l); g_assert_cmpint(t->type, ==, TMPL_TOKEN_COLON); tmpl_token_free(t);
  t = tmpl_lexer_next(l); g_assert_cmpint(t->type, ==, TMPL_TOKEN_LBRACE); tmpl_token_free(t);
  t = tmpl_lexer_next(l); g_assert_cmpint(t->type, ==, TMPL_TOKEN_RBRACE); tmpl_token_free(t);
  t = tmpl_lexer_next(l); g_assert_cmpint(t->type, ==, TMPL_TOKEN_EOF); tmpl_token_free(t);

  tmpl_lexer_free(l);
}
static void test_lexer_string(void) {
  TmplLexer *l = tmpl_lexer_new("\"hello world\"");
  TmplToken *t = tmpl_lexer_next(l);
  g_assert_cmpint(t->type, ==, TMPL_TOKEN_STRING);
  g_assert_cmpstr(t->text, ==, "hello world");
  tmpl_token_free(t);
  tmpl_lexer_free(l);
}
static void test_lexer_arrow(void) {
  TmplLexer *l = tmpl_lexer_new("->");
  TmplToken *t = tmpl_lexer_next(l);
  g_assert_cmpint(t->type, ==, TMPL_TOKEN_ARROW);
  tmpl_token_free(t);
  tmpl_lexer_free(l);
}
static void test_lexer_brackets(void) {
  TmplLexer *l = tmpl_lexer_new("[\"key\"]");
  TmplToken *t;
  t = tmpl_lexer_next(l); g_assert_cmpint(t->type, ==, TMPL_TOKEN_LBRACKET); tmpl_token_free(t);
  t = tmpl_lexer_next(l); g_assert_cmpint(t->type, ==, TMPL_TOKEN_STRING); g_assert_cmpstr(t->text, ==, "key"); tmpl_token_free(t);
  t = tmpl_lexer_next(l); g_assert_cmpint(t->type, ==, TMPL_TOKEN_RBRACKET); tmpl_token_free(t);
  tmpl_lexer_free(l);
}

int main(int argc, char **argv) {
  g_test_init(&argc, &argv, NULL);
  g_test_add_func("/tmpl/lexer/simple", test_lexer_simple);
  g_test_add_func("/tmpl/lexer/string", test_lexer_string);
  g_test_add_func("/tmpl/lexer/arrow", test_lexer_arrow);
  g_test_add_func("/tmpl/lexer/brackets", test_lexer_brackets);
  return g_test_run();
}
