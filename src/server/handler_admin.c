#include "http_internal.h"
#include "log.h"
#include "philatelist/auth.h"
#include "philatelist/collection.h"
#include "philatelist/input.h"
#include "philatelist/render.h"
#include "philatelist/session.h"
#include "philatelist/share.h"
#include "philatelist/stamp.h"
#include "philatelist/storage.h"
#include "philatelist/tag.h"
#include <string.h>

void philatelist_handler_admin_login_get(const PhilatelistConfig *c, PhilatelistHttpResponse *r)
{ (void)c; set_html_response(r, 200, philatelist_render_admin_login()); }

void philatelist_handler_admin_dashboard(const PhilatelistConfig *config, const PhilatelistHttpRequest *req,
                                          PhilatelistHttpResponse *r, const gchar *user)
{
  GError *error = NULL;
  GPtrArray *collections = config ? philatelist_collection_list_all(config, &error) : NULL;
  set_html_response(r, 200,
    collections ? philatelist_render_admin_dashboard(collections, request_cookie_value(req, "philatelist_session"))
                : g_strdup_printf("<!DOCTYPE html><html><body><h1>Admin</h1><p>Welcome, %s</p></body></html>", user));
  if (collections) g_ptr_array_unref(collections); else g_clear_error(&error);
}

void philatelist_handler_admin_collection_new(const PhilatelistConfig *c, const PhilatelistHttpRequest *req,
                                               PhilatelistHttpResponse *r)
{
  (void)c;
  set_html_response(r, 200, philatelist_render_admin_collection_form(NULL,NULL,NULL,NULL,TRUE,
    request_cookie_value(req, "philatelist_session")));
}

void philatelist_handler_admin_collection_edit(const PhilatelistConfig *config, const PhilatelistHttpRequest *req,
                                                PhilatelistHttpResponse *r, const gchar *slug)
{
  PhilatelistCollection *col = NULL; GError *error = NULL;
  if (config && philatelist_collection_get_by_slug(config,slug,&col,&error) && col) {
    set_html_response(r, 200, philatelist_render_admin_collection_edit_form(col,NULL,
      request_cookie_value(req, "philatelist_session")));
    philatelist_collection_free(col);
  } else {
    g_clear_error(&error);
    set_html_response(r, 404, g_strdup("<!DOCTYPE html><html><body><h1>Not Found</h1></body></html>"));
  }
}

void philatelist_handler_admin_collection_history(const PhilatelistConfig *config, const PhilatelistHttpRequest *req,
                                                   PhilatelistHttpResponse *r, const gchar *slug)
{
  PhilatelistCollection *col = NULL; GPtrArray *revs = NULL; GError *error = NULL;
  if (config && philatelist_collection_get_by_slug(config,slug,&col,&error) && col) {
    revs = philatelist_collection_revision_list(config, slug, &error);
    if (revs) {
      set_html_response(r, 200, philatelist_render_admin_collection_history(col, revs,
        request_cookie_value(req, "philatelist_session")));
      g_ptr_array_unref(revs);
    } else { g_clear_error(&error); set_html_response(r,500,g_strdup("<!DOCTYPE html><html><body><h1>Server Error</h1></body></html>")); }
    philatelist_collection_free(col);
  } else { g_clear_error(&error); set_html_response(r,404,g_strdup("<!DOCTYPE html><html><body><h1>Not Found</h1></body></html>")); }
}

void philatelist_handler_admin_share_new(const PhilatelistConfig *config, const PhilatelistHttpRequest *req,
                                          PhilatelistHttpResponse *r, const gchar *slug)
{
  PhilatelistCollection *col = NULL; GError *error = NULL;
  if (config && philatelist_collection_get_by_slug(config,slug,&col,&error) && col) {
    set_html_response(r, 200, philatelist_render_admin_share_form(col,NULL,
      request_cookie_value(req, "philatelist_session")));
    philatelist_collection_free(col);
  } else { g_clear_error(&error); set_html_response(r,404,g_strdup("<!DOCTYPE html><html><body><h1>Not Found</h1></body></html>")); }
}

void philatelist_handler_admin_stamp_new(const PhilatelistConfig *config, const PhilatelistHttpRequest *req,
                                          PhilatelistHttpResponse *r, const gchar *slug)
{
  PhilatelistCollection *col = NULL; GError *error = NULL;
  if (config && philatelist_collection_get_by_slug(config,slug,&col,&error) && col) {
    set_html_response(r, 200, philatelist_render_admin_stamp_form(col,NULL,NULL,NULL,NULL,
      request_cookie_value(req, "philatelist_session")));
    philatelist_collection_free(col);
  } else { g_clear_error(&error); set_html_response(r,404,g_strdup("<!DOCTYPE html><html><body><h1>Not Found</h1></body></html>")); }
}

void philatelist_handler_admin_tag_new(const PhilatelistConfig *config, const PhilatelistHttpRequest *req,
                                        PhilatelistHttpResponse *r, const gchar *id_text)
{
  guint64 stamp_id = 0; PhilatelistStamp *stamp = NULL; GError *error = NULL;
  if (philatelist_input_parse_uint64(id_text,&stamp_id,&error) && config &&
      philatelist_stamp_get_by_id(config,(gint64)stamp_id,&stamp,&error) && stamp) {
    set_html_response(r, 200, philatelist_render_admin_tag_form(stamp,NULL,NULL,NULL,
      request_cookie_value(req, "philatelist_session")));
    philatelist_stamp_free(stamp);
  } else { g_clear_error(&error); set_html_response(r,404,g_strdup("<!DOCTYPE html><html><body><h1>Not Found</h1></body></html>")); }
}

void philatelist_handler_admin_login_post(const PhilatelistConfig *config, const PhilatelistHttpRequest *req,
                                           PhilatelistHttpResponse *r)
{
  if (!config) { set_html_response(r,500,g_strdup("<!DOCTYPE html><html><body><h1>Server Error</h1></body></html>")); return; }
  gchar *u = request_form_value(req, "username");
  gchar *p = request_form_value(req, "password");
  if (!u || !p) { g_free(u); g_free(p); set_html_response(r,400,philatelist_render_admin_login()); return; }
  gboolean auth = FALSE; gchar *tok = NULL; GError *error = NULL;
  if (!philatelist_auth_authenticate_admin(config,u,p,&auth,&error) || !auth ||
      !philatelist_session_create_for_admin(config,u,&tok,&error)) {
    g_clear_error(&error); g_free(u); g_free(p); g_free(tok);
    set_html_response(r,401,philatelist_render_admin_login()); return;
  }
  set_redirect_response(r,303,"/admin");
  set_response_header(r,"Set-Cookie",g_strdup_printf("philatelist_session=%s; HttpOnly; Path=/; SameSite=Lax",tok));
  g_free(u); g_free(p); g_free(tok);
}

void philatelist_handler_share_post(const PhilatelistConfig *config, const PhilatelistHttpRequest *req,
                                     PhilatelistHttpResponse *r)
{
  const gchar *tok = req->path + strlen("/share/");
  gchar *pw = request_form_value(req, "password");
  gboolean auth = FALSE; gint64 cid = 0; GError *error = NULL;
  PhilatelistCollection *col = NULL; GPtrArray *stamps = NULL;
  if (config && tok[0] && pw &&
      philatelist_share_authenticate_collection_link(config,tok,pw,&auth,&cid,&error) && cid && auth &&
      philatelist_collection_get_by_id(config,cid,&col,&error) && col) {
    stamps = philatelist_stamp_list_for_collection(config,cid,&error);
    if (stamps) { set_html_response(r,200,philatelist_render_shared_collection_detail(col,stamps)); g_ptr_array_unref(stamps); }
    else { g_clear_error(&error); set_html_response(r,500,g_strdup("<!DOCTYPE html><html><body><h1>Server Error</h1></body></html>")); }
    philatelist_collection_free(col);
  } else if (cid) {
    g_clear_error(&error); set_html_response(r,401,philatelist_render_share_password_form(req->path,"密码错误"));
  } else { g_clear_error(&error); set_html_response(r,404,g_strdup("<!DOCTYPE html><html><body><h1>Not Found</h1></body></html>")); }
  g_free(pw);
}

void philatelist_handler_admin_collection_create_post(const PhilatelistConfig *c, const PhilatelistHttpRequest *q, PhilatelistHttpResponse *r, const gchar *csrf)
{ gchar*sl=request_form_value(q,"slug"),*ti=request_form_value(q,"title"),*de=request_form_value(q,"description");GError*E=NULL;
  if(!sl||!ti||!philatelist_collection_create(c,sl,ti,de?de:"",request_checkbox_enabled(q,"is_public"),NULL,&E))
  {const gchar*m=E?E->message:"invalid";
   set_html_response(r,(E&&g_error_matches(E,PHILATELIST_COLLECTION_ERROR,PHILATELIST_COLLECTION_ERROR_ALREADY_EXISTS))?409:400,
     philatelist_render_admin_collection_form(m,sl,ti,de,request_checkbox_enabled(q,"is_public"),csrf));g_clear_error(&E);}
  else set_redirect_response(r,303,"/admin");g_free(sl);g_free(ti);g_free(de);}
