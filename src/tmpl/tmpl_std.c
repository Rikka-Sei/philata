#include "tmpl_renderer.h"
#include "tmpl_value.h"

static const gchar *strip_quotes(const gchar *s) {
  if (!s) return "";
  gsize len = strlen(s);
  if (len >= 2 && s[0] == '"' && s[len-1] == '"') {
    static gchar buf[256];
    gsize n = len - 2 < 255 ? len - 2 : 255;
    memcpy(buf, s + 1, n); buf[n] = 0;
    return buf;
  }
  return s;
}

static gchar *block_for_render(const TmplAstNode *block, GHashTable *ctx, GError **error) {
  gchar *iter_name = NULL, *item_name = NULL;
  for (guint i = 0; block->block.attrs && i < block->block.attrs->len; i++) {
    TmplAstNode *attr = g_ptr_array_index(block->block.attrs, i);
    if (g_strcmp0(attr->attr.name, "iter") == 0) iter_name = g_strdup(strip_quotes(attr->attr.value_expr));
    if (g_strcmp0(attr->attr.name, "item") == 0) item_name = g_strdup(strip_quotes(attr->attr.value_expr));
  }
  if (!iter_name || !item_name) { g_set_error(error, g_quark_from_static_string("tmpl-std"), 1, "tmpl:for missing iter or item"); g_free(iter_name); g_free(item_name); return NULL; }
  TmplValue *list = g_hash_table_lookup(ctx, iter_name);
  if (!list || tmpl_value_type(list) != TMPL_VAL_LIST) { g_set_error(error, g_quark_from_static_string("tmpl-std"), 1, "tmpl:for iter not a list: %s", iter_name); g_free(iter_name); g_free(item_name); return NULL; }
  GString *out = g_string_new(NULL);
  for (guint i = 0; i < tmpl_value_list_len(list); i++) {
    TmplValue *item = tmpl_value_list_get(list, i);
    g_hash_table_insert(ctx, g_strdup(item_name), item);
    for (guint j = 0; block->block.children && j < block->block.children->len; j++) {
      gchar *s = tmpl_render(g_ptr_array_index(block->block.children, j), ctx, NULL, error);
      if (!s) { g_string_free(out, TRUE); g_free(iter_name); g_free(item_name); return NULL; }
      g_string_append(out, s); g_free(s);
    }
  }
  g_free(iter_name); g_free(item_name);
  return g_string_free(out, FALSE);
}

static gchar *block_if_render(const TmplAstNode *block, GHashTable *ctx, GError **error) {
  const gchar *cond_name = NULL;
  for (guint i = 0; block->block.attrs && i < block->block.attrs->len; i++) {
    TmplAstNode *attr = g_ptr_array_index(block->block.attrs, i);
    if (g_strcmp0(attr->attr.name, "cond") == 0) cond_name = strip_quotes(attr->attr.value_expr);
  }
  if (!cond_name) { g_set_error(error, g_quark_from_static_string("tmpl-std"), 1, "tmpl:if missing cond"); return NULL; }
  TmplValue *val = g_hash_table_lookup(ctx, cond_name);
  if (!val || tmpl_value_type(val) != TMPL_VAL_BOOL || !tmpl_value_as_bool(val)) return g_strdup("");
  GString *out = g_string_new(NULL);
  for (guint j = 0; block->block.children && j < block->block.children->len; j++) {
    gchar *s = tmpl_render(g_ptr_array_index(block->block.children, j), ctx, NULL, error);
    if (!s) { g_string_free(out, TRUE); return NULL; }
    g_string_append(out, s); g_free(s);
  }
  return g_string_free(out, FALSE);
}

const TmplBlockProvider tmpl_std_block_for = { "tmpl:for", block_for_render };
const TmplBlockProvider tmpl_std_block_if = { "tmpl:if", block_if_render };
