#include "http_internal.h"
#include <glib/gstdio.h>
#include <string.h>
#include "log.h"
#include "philatelist/auth.h"
#include "philatelist/collection.h"
#include "philatelist/comment.h"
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
                : philatelist_render_error_page(200, "管理面板", user));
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
    set_html_response(r, 404, philatelist_render_error_page(404, "未找到", "页面不存在"));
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
    } else { g_clear_error(&error); set_html_response(r,500,philatelist_render_error_page(500, "服务器错误", "服务器内部错误")); }
    philatelist_collection_free(col);
  } else { g_clear_error(&error); set_html_response(r,404,philatelist_render_error_page(404, "未找到", "页面不存在")); }
}

void philatelist_handler_admin_comments(const PhilatelistConfig *config, const PhilatelistHttpRequest *req,
                                        PhilatelistHttpResponse *r)
{
  GError *error = NULL;
  GPtrArray *comments = config != NULL ? philatelist_comment_list_for_moderation(config, &error) : NULL;
  if (comments != NULL) {
    set_html_response(r, 200, philatelist_render_admin_comments(comments,
      request_cookie_value(req, "philatelist_session")));
    g_ptr_array_unref(comments);
  } else {
    g_clear_error(&error);
    set_html_response(r, 500, philatelist_render_error_page(500, "服务器错误", "服务器内部错误"));
  }
}

void philatelist_handler_admin_comment_moderate_post(const PhilatelistConfig *config, const PhilatelistHttpRequest *req,
                                                     PhilatelistHttpResponse *r, const gchar *id_text)
{
  guint64 comment_id = 0;
  gchar *action = request_form_value(req, "action");
  const gchar *status = NULL;
  gboolean updated = FALSE;
  GError *error = NULL;

  if (g_strcmp0(action, "approve") == 0) {
    status = "approved";
  } else if (g_strcmp0(action, "spam") == 0) {
    status = "spam";
  } else if (g_strcmp0(action, "delete") == 0) {
    status = "deleted";
  }

  if (status != NULL && id_text != NULL &&
      philatelist_input_parse_uint64(id_text, &comment_id, &error) &&
      philatelist_comment_set_status(config, (gint64) comment_id, status, &updated, &error)) {
    set_redirect_response(r, 303, "/admin/comments");
  } else {
    g_clear_error(&error);
    set_html_response(r, 400, philatelist_render_error_page(400, "请求无效", "请求参数无效"));
  }
  g_free(action);
}

void philatelist_handler_admin_share_new(const PhilatelistConfig *config, const PhilatelistHttpRequest *req,
                                          PhilatelistHttpResponse *r, const gchar *slug)
{
  PhilatelistCollection *col = NULL; GError *error = NULL;
  if (config && philatelist_collection_get_by_slug(config,slug,&col,&error) && col) {
    set_html_response(r, 200, philatelist_render_admin_share_form(col,NULL,
      request_cookie_value(req, "philatelist_session")));
    philatelist_collection_free(col);
  } else { g_clear_error(&error); set_html_response(r,404,philatelist_render_error_page(404, "未找到", "页面不存在")); }
}

void philatelist_handler_admin_stamp_new(const PhilatelistConfig *config, const PhilatelistHttpRequest *req,
                                          PhilatelistHttpResponse *r, const gchar *slug)
{
  PhilatelistCollection *col = NULL; GError *error = NULL;
  if (config && philatelist_collection_get_by_slug(config,slug,&col,&error) && col) {
    set_html_response(r, 200, philatelist_render_admin_stamp_form(col,NULL,NULL,NULL,NULL,
      request_cookie_value(req, "philatelist_session")));
    philatelist_collection_free(col);
  } else { g_clear_error(&error); set_html_response(r,404,philatelist_render_error_page(404, "未找到", "页面不存在")); }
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
  } else { g_clear_error(&error); set_html_response(r,404,philatelist_render_error_page(404, "未找到", "页面不存在")); }
}

void philatelist_handler_admin_login_post(const PhilatelistConfig *config, const PhilatelistHttpRequest *req,
                                           PhilatelistHttpResponse *r)
{
  if (!config) { set_html_response(r,500,philatelist_render_error_page(500, "服务器错误", "服务器内部错误")); return; }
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
    else { g_clear_error(&error); set_html_response(r,500,philatelist_render_error_page(500, "服务器错误", "服务器内部错误")); }
    philatelist_collection_free(col);
  } else if (cid) {
    g_clear_error(&error); set_html_response(r,401,philatelist_render_share_password_form(req->path,"密码错误"));
  } else { g_clear_error(&error); set_html_response(r,404,philatelist_render_error_page(404, "未找到", "页面不存在")); }
  g_free(pw);
}

void philatelist_handler_admin_collection_create_post(const PhilatelistConfig *c, const PhilatelistHttpRequest *q, PhilatelistHttpResponse *r, const gchar *csrf)
{ gchar*sl=request_form_value(q,"slug"),*ti=request_form_value(q,"title"),*de=request_form_value(q,"description");GError*E=NULL;
  if(!sl||!ti||!philatelist_collection_create(c,sl,ti,de?de:"",request_checkbox_enabled(q,"is_public"),NULL,&E))
  {const gchar*m=E?E->message:"invalid";
   set_html_response(r,(E&&g_error_matches(E,PHILATELIST_COLLECTION_ERROR,PHILATELIST_COLLECTION_ERROR_ALREADY_EXISTS))?409:400,
     philatelist_render_admin_collection_form(m,sl,ti,de,request_checkbox_enabled(q,"is_public"),csrf));g_clear_error(&E);}
  else set_redirect_response(r,303,"/admin");g_free(sl);g_free(ti);g_free(de);}

void philatelist_handler_admin_restore_post(const PhilatelistConfig *c, const PhilatelistHttpRequest *q, PhilatelistHttpResponse *r, const gchar *id_text)
{ (void)q; guint64 rid; gboolean R; GError *E=NULL;
  if(!philatelist_input_parse_uint64(id_text,&rid,&E)||!philatelist_collection_restore_revision(c,(gint64)rid,&R,&E))
  {g_clear_error(&E);set_html_response(r,400,philatelist_render_error_page(400, "请求无效", "请求参数无效"));}
  else set_redirect_response(r,303,"/admin");}

void philatelist_handler_admin_shares_post(const PhilatelistConfig *c, const PhilatelistHttpRequest *q, PhilatelistHttpResponse *r, const gchar *slug, const gchar *csrf)
{ PhilatelistCollection *col=NULL; gchar *pw=request_form_value(q,"password"),*tok=NULL; gchar *days_text=request_form_value(q,"valid_days"); gchar *expires_at=NULL; GError *E=NULL;
  if(days_text&&days_text[0]){ guint64 days=0; if(philatelist_input_parse_uint64(days_text,&days,NULL)&&days>0){ GDateTime *now=g_date_time_new_now_utc(); GDateTime *exp=g_date_time_add_days(now,(gint)days); expires_at=g_date_time_format(exp,"%Y-%m-%d %H:%M:%S"); g_date_time_unref(now); g_date_time_unref(exp); } }
  if(c&&philatelist_collection_get_by_slug(c,slug,&col,&E)&&col&&pw&&philatelist_share_create_collection_link(c,col->id,pw,expires_at,&tok,&E)&&tok)
  {gchar *p=g_strdup_printf("/share/%s",tok);set_html_response(r,200,philatelist_render_admin_share_created(col,p));g_free(p);}
  else{const gchar*m=E?E->message:"invalid";if(col)set_html_response(r,400,philatelist_render_admin_share_form(col,m,csrf));
  else set_html_response(r,404,philatelist_render_error_page(404, "未找到", "页面不存在"));g_clear_error(&E);}
  philatelist_collection_free(col);g_free(pw);g_free(tok);g_free(days_text);g_free(expires_at);}

void philatelist_handler_admin_update_post(const PhilatelistConfig *c, const PhilatelistHttpRequest *q, PhilatelistHttpResponse *r, const gchar *slug, const gchar *csrf)
{ gchar*ns=request_form_value(q,"slug"),*ti=request_form_value(q,"title"),*de=request_form_value(q,"description");
  gboolean up=FALSE;PhilatelistCollection*col=NULL;GError*E=NULL;
  if(c&&philatelist_collection_get_by_slug(c,slug,&col,&E)&&col&&ns&&ti&&
     philatelist_collection_update(c,slug,ns,ti,de?de:"",request_checkbox_enabled(q,"is_public"),&up,&E)&&up){set_redirect_response(r,303,"/admin");}
  else{const gchar*m=E?E->message:"invalid";
    if(!col&&c){g_clear_error(&E);set_html_response(r,404,philatelist_render_error_page(404, "未找到", "页面不存在"));}
    else{if(col){g_free(col->slug);col->slug=g_strdup(ns?ns:"");g_free(col->title);col->title=g_strdup(ti?ti:"");g_free(col->description);col->description=g_strdup(de?de:"");col->is_public=request_checkbox_enabled(q,"is_public");}
    set_html_response(r,(E&&g_error_matches(E,PHILATELIST_COLLECTION_ERROR,PHILATELIST_COLLECTION_ERROR_ALREADY_EXISTS))?409:400,
      philatelist_render_admin_collection_edit_form(col,m,csrf));g_clear_error(&E);}}
  philatelist_collection_free(col);g_free(ns);g_free(ti);g_free(de);}

void philatelist_handler_admin_delete_post(const PhilatelistConfig *c, const PhilatelistHttpRequest *q, PhilatelistHttpResponse *r, const gchar *slug)
{ (void)q;PhilatelistCollection*col=NULL;GPtrArray*st=NULL;gboolean del=FALSE;GError*E=NULL;
  if(c&&philatelist_collection_get_by_slug(c,slug,&col,&E)&&col){st=philatelist_stamp_list_for_collection(c,col->id,&E);g_clear_error(&E);}else g_clear_error(&E);
  if(!philatelist_collection_delete(c,slug,&del,&E)){g_clear_error(&E);set_html_response(r,500,philatelist_render_error_page(500, "服务器错误", "服务器内部错误"));}
  else{if(del&&st)for(guint i=0;i<st->len;i++){PhilatelistStamp*s=g_ptr_array_index(st,i);if(s&&s->image_path&&s->image_path[0]){gchar*ap=philatelist_storage_absolute_path(c,s->image_path);if(ap){g_remove(ap);g_free(ap);}}}set_redirect_response(r,303,"/admin");}
  if(st)g_ptr_array_unref(st);philatelist_collection_free(col);}

void philatelist_handler_admin_logout_post(const PhilatelistConfig *c, const PhilatelistHttpRequest *q, PhilatelistHttpResponse *r, const gchar *csrf)
{ (void)q;GError*E=NULL;if(!philatelist_session_revoke(c,csrf,&E)){g_clear_error(&E);set_html_response(r,500,philatelist_render_error_page(500, "服务器错误", "服务器内部错误"));return;}
  set_redirect_response(r,303,"/admin/login");set_response_header(r,"Set-Cookie","philatelist_session=; HttpOnly; Path=/; SameSite=Lax; Max-Age=0");}

void philatelist_handler_admin_stamp_create_post(const PhilatelistConfig *c, const PhilatelistHttpRequest *q, PhilatelistHttpResponse *r, const gchar *csrf)
{ gchar*sl=request_form_value(q,"collection_slug"),*ti=request_form_value(q,"title"),*de=request_form_value(q,"description"),*ip=NULL;PhilatelistCollection*col=NULL;
  PhilatelistHttpUpload*up=request_file_value(q,"image");GError*E=NULL;
  if(!sl||!ti){g_free(sl);g_free(ti);g_free(de);set_html_response(r,400,philatelist_render_error_page(400, "请求无效", "请求参数无效"));return;}
  if(!philatelist_collection_get_by_slug(c,sl,&col,&E)||!col){g_clear_error(&E);g_free(sl);g_free(ti);g_free(de);philatelist_collection_free(col);
    set_html_response(r,404,philatelist_render_error_page(404, "收藏不存在", "找不到该收藏"));return;}
  if(up&&up->data&&up->data->len>0){if(!philatelist_storage_store_image(c,up->filename?up->filename:"",up->data->data,up->data->len,&ip,&E)){g_clear_error(&E);g_free(ip);ip=NULL;}}
  if(philatelist_stamp_create(c,col->id,ti,de?de:"",ip?ip:"",NULL,&E))set_redirect_response(r,303,g_strdup_printf("/admin/collections/%s/stamps/new",sl));
  else{const gchar*m=E?E->message:"invalid";set_html_response(r,400,philatelist_render_admin_stamp_form(col,m,ti,de,ip,csrf));g_clear_error(&E);}
  philatelist_collection_free(col);g_free(sl);g_free(ti);g_free(de);g_free(ip);}

void philatelist_handler_admin_tag_create_post(const PhilatelistConfig *c, const PhilatelistHttpRequest *q, PhilatelistHttpResponse *r, const gchar *id_text, const gchar *csrf)
{ guint64 sid=0;PhilatelistStamp*st=NULL;gchar*cat=request_form_value(q,"category"),*val=request_form_value(q,"value");GError*E=NULL;
  if(!philatelist_input_parse_uint64(id_text,&sid,&E)||!c||!philatelist_stamp_get_by_id(c,(gint64)sid,&st,&E)||!st)
  {g_clear_error(&E);philatelist_stamp_free(st);g_free(cat);g_free(val);set_html_response(r,404,philatelist_render_error_page(404, "未找到", "页面不存在"));return;}
  if(!cat||!val){g_free(cat);g_free(val);philatelist_stamp_free(st);set_html_response(r,400,philatelist_render_error_page(400, "请求无效", "请求参数无效"));return;}
  if(philatelist_tag_attach_to_stamp(c,(gint64)sid,cat,val,NULL,&E))set_redirect_response(r,303,g_strdup_printf("/admin/stamps/%s/tags/new",id_text));
  else{const gchar*m=E?E->message:"invalid";set_html_response(r,400,philatelist_render_admin_tag_form(st,m,cat,val,csrf));g_clear_error(&E);}
  philatelist_stamp_free(st);g_free(cat);g_free(val);}
