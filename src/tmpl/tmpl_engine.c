#include "tmpl_engine.h"
#include "tmpl_parser.h"
#include "tmpl_resolver.h"

struct _TmplEngine {
  GHashTable *cache;
  GPtrArray *providers;
};

GQuark tmpl_engine_error_quark(void) { return g_quark_from_static_string("tmpl-engine-error"); }

TmplEngine *tmpl_engine_new(GError **error) {
  (void)error;
  TmplEngine *e = g_new0(TmplEngine, 1);
  e->cache = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, (GDestroyNotify)tmpl_ast_free);
  e->providers = g_ptr_array_new();
  return e;
}
void tmpl_engine_free(TmplEngine *e) {
  if (!e) return;
  g_hash_table_unref(e->cache);
  g_ptr_array_unref(e->providers);
  g_free(e);
}
gboolean tmpl_engine_register_block(TmplEngine *e, const TmplBlockProvider *p) {
  g_ptr_array_add(e->providers, (gpointer)p);
  return TRUE;
}
gboolean tmpl_engine_load(TmplEngine *e, const gchar *name, const gchar *source, GError **error) {
  TmplAstNode *ast = tmpl_parse(source, error);
  if (!ast) return FALSE;
  if (!tmpl_resolve(ast, error)) { tmpl_ast_free(ast); return FALSE; }
  g_hash_table_insert(e->cache, g_strdup(name), ast);
  return TRUE;
}
gboolean tmpl_engine_load_file(TmplEngine *e, const gchar *name, const gchar *path, GError **error) {
  gchar *contents = NULL;
  if (!g_file_get_contents(path, &contents, NULL, error)) return FALSE;
  gboolean ok = tmpl_engine_load(e, name, contents, error);
  g_free(contents);
  return ok;
}
gchar *tmpl_engine_render(TmplEngine *e, const gchar *name, GHashTable *ctx, GError **error) {
  TmplAstNode *ast = g_hash_table_lookup(e->cache, name);
  if (!ast) { g_set_error(error, TMPL_ENGINE_ERROR, 1, "template not found: %s", name); return NULL; }
  return tmpl_render(ast, ctx, e->providers, error);
}
