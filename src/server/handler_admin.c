#include "http_internal.h"
#include <glib/gstdio.h>
#include <string.h>
#include "log.h"
#include "philata/auth.h"
#include "philata/backup.h"
#include "philata/collection.h"
#include "philata/comment.h"
#include "philata/input.h"
#include "philata/rate_limit.h"
#include "philata/render.h"
#include "philata/session.h"
#include "philata/share.h"
#include "philata/stamp.h"
#include "philata/storage.h"
#include "philata/tag.h"
#include "philata/settings.h"
#include <string.h>
/* 登录暴力破解限流（§6）：按客户端 IP 令牌桶。懒初始化，进程内共享。
 * limits.login_rate_capacity<=0 时禁用（返回 NULL），便于测试与按需关闭。 */
static PhilataRateLimiter *
login_rate_limiter(const PhilataConfig *config)
{
  static gsize once = 0;
  static PhilataRateLimiter *limiter = NULL;

  if (g_once_init_enter(&once)) {
    guint capacity = (config != NULL) ? config->limits.login_rate_capacity : 0;
    guint window_sec = (config != NULL && config->limits.login_rate_window_sec > 0)
                           ? config->limits.login_rate_window_sec
                           : 60;
    limiter = capacity > 0
                  ? philata_rate_limiter_new(capacity,
                                                 (gint64) window_sec * G_GINT64_CONSTANT(1000000))
                  : NULL;
    g_once_init_leave(&once, 1);
  }
  return limiter;
}
/* 分享链接密码暴力破解限流（§6）：按分享 token 令牌桶。懒初始化。
 * limits.share_rate_capacity<=0 时禁用（返回 NULL）。 */
static PhilataRateLimiter *
share_rate_limiter(const PhilataConfig *config)
{
  static gsize once = 0;
  static PhilataRateLimiter *limiter = NULL;

  if (g_once_init_enter(&once)) {
    guint capacity = (config != NULL) ? config->limits.share_rate_capacity : 0;
    guint window_sec = (config != NULL && config->limits.share_rate_window_sec > 0)
                           ? config->limits.share_rate_window_sec
                           : 60;
    limiter = capacity > 0
                  ? philata_rate_limiter_new(capacity,
                                                 (gint64) window_sec * G_GINT64_CONSTANT(1000000))
                  : NULL;
    g_once_init_leave(&once, 1);
  }
  return limiter;
}

void philata_handler_admin_login_get(const PhilataConfig *c, PhilataHttpResponse *r)
{ (void)c; set_html_response(r, 200, philata_render_admin_login()); }

void philata_handler_admin_dashboard(const PhilataConfig *config, const PhilataHttpRequest *req,
                                          PhilataHttpResponse *r, const gchar *user)
{
  GError *error = NULL;
  GPtrArray *collections = config ? philata_collection_list_all(config, &error) : NULL;
  set_html_response(r, 200,
    collections ? philata_render_admin_dashboard(collections, request_cookie_value(req, "philata_session"))
                : philata_render_error_page(200, "管理面板", user));
  if (collections) g_ptr_array_unref(collections); else g_clear_error(&error);
}

void philata_handler_admin_collection_new(const PhilataConfig *c, const PhilataHttpRequest *req,
                                               PhilataHttpResponse *r)
{
  (void)c;
  set_html_response(r, 200, philata_render_admin_collection_form(NULL,NULL,NULL,NULL,TRUE,
    request_cookie_value(req, "philata_session")));
}

void philata_handler_admin_collection_edit(const PhilataConfig *config, const PhilataHttpRequest *req,
                                                PhilataHttpResponse *r, const gchar *slug)
{
  PhilataCollection *col = NULL; GError *error = NULL;
  if (config && philata_collection_get_by_slug(config,slug,&col,&error) && col) {
    GPtrArray *stamps = philata_stamp_list_for_collection(config, col->id, NULL);
    set_html_response(r, 200, philata_render_admin_collection_edit_form(col, stamps, NULL,
      request_cookie_value(req, "philata_session")));
    if (stamps != NULL) g_ptr_array_unref(stamps);
    philata_collection_free(col);
  } else {
    g_clear_error(&error);
    set_html_response(r, 404, philata_render_error_page(404, "未找到", "页面不存在"));
  }
}

void philata_handler_admin_collection_history(const PhilataConfig *config, const PhilataHttpRequest *req,
                                                   PhilataHttpResponse *r, const gchar *slug)
{
  PhilataCollection *col = NULL; GPtrArray *revs = NULL; GError *error = NULL;
  if (config && philata_collection_get_by_slug(config,slug,&col,&error) && col) {
    revs = philata_collection_revision_list(config, slug, &error);
    if (revs) {
      set_html_response(r, 200, philata_render_admin_collection_history(col, revs,
        request_cookie_value(req, "philata_session")));
      g_ptr_array_unref(revs);
    } else { g_clear_error(&error); set_html_response(r,500,philata_render_error_page(500, "服务器错误", "服务器内部错误")); }
    philata_collection_free(col);
  } else { g_clear_error(&error); set_html_response(r,404,philata_render_error_page(404, "未找到", "页面不存在")); }
}

void philata_handler_admin_comments(const PhilataConfig *config, const PhilataHttpRequest *req,
                                        PhilataHttpResponse *r)
{
  GError *error = NULL;
  GPtrArray *comments = config != NULL ? philata_comment_list_for_moderation(config, &error) : NULL;
  if (comments != NULL) {
    set_html_response(r, 200, philata_render_admin_comments(comments,
      request_cookie_value(req, "philata_session")));
    g_ptr_array_unref(comments);
  } else {
    g_clear_error(&error);
    set_html_response(r, 500, philata_render_error_page(500, "服务器错误", "服务器内部错误"));
  }
}

void philata_handler_admin_comment_moderate_post(const PhilataConfig *config, const PhilataHttpRequest *req,
                                                     PhilataHttpResponse *r, const gchar *id_text)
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
      philata_input_parse_uint64(id_text, &comment_id, &error) &&
      philata_comment_set_status(config, (gint64) comment_id, status, &updated, &error)) {
    set_redirect_response(r, 303, "/admin/comments");
  } else {
    g_clear_error(&error);
    set_html_response(r, 400, philata_render_error_page(400, "请求无效", "请求参数无效"));
  }
  g_free(action);
}

void philata_handler_admin_share_new(const PhilataConfig *config, const PhilataHttpRequest *req,
                                          PhilataHttpResponse *r, const gchar *slug)
{
  PhilataCollection *col = NULL; GError *error = NULL;
  if (config && philata_collection_get_by_slug(config,slug,&col,&error) && col) {
    set_html_response(r, 200, philata_render_admin_share_form(col,NULL,
      request_cookie_value(req, "philata_session")));
    philata_collection_free(col);
  } else { g_clear_error(&error); set_html_response(r,404,philata_render_error_page(404, "未找到", "页面不存在")); }
}

void philata_handler_admin_stamp_new(const PhilataConfig *config, const PhilataHttpRequest *req,
                                          PhilataHttpResponse *r, const gchar *slug)
{
  PhilataCollection *col = NULL; GError *error = NULL;
  if (config && philata_collection_get_by_slug(config,slug,&col,&error) && col) {
    set_html_response(r, 200, philata_render_admin_stamp_form(col,NULL,NULL,NULL,NULL,
      request_cookie_value(req, "philata_session")));
    philata_collection_free(col);
  } else { g_clear_error(&error); set_html_response(r,404,philata_render_error_page(404, "未找到", "页面不存在")); }
}

void philata_handler_admin_tag_new(const PhilataConfig *config, const PhilataHttpRequest *req,
                                        PhilataHttpResponse *r, const gchar *id_text)
{
  guint64 stamp_id = 0; PhilataStamp *stamp = NULL; GError *error = NULL;
  if (philata_input_parse_uint64(id_text,&stamp_id,&error) && config &&
      philata_stamp_get_by_id(config,(gint64)stamp_id,&stamp,&error) && stamp) {
    set_html_response(r, 200, philata_render_admin_tag_form(stamp,NULL,NULL,NULL,
      request_cookie_value(req, "philata_session")));
    philata_stamp_free(stamp);
  } else { g_clear_error(&error); set_html_response(r,404,philata_render_error_page(404, "未找到", "页面不存在")); }
}

void philata_handler_admin_login_post(const PhilataConfig *config, const PhilataHttpRequest *req,
                                           PhilataHttpResponse *r)
{
  if (!config) { set_html_response(r,500,philata_render_error_page(500, "服务器错误", "服务器内部错误")); return; }
  gchar *u = request_form_value(req, "username");
  gchar *p = request_form_value(req, "password");
  if (!u || !p) { g_free(u); g_free(p); set_html_response(r,400,philata_render_admin_login()); return; }
  /* 登录暴力破解限流（§6）：认证前按客户端 IP 令牌桶拦截。超限返回 429。
   * limiter 为 NULL（capacity<=0）时不禁用，直接放行。 */
  { PhilataRateLimiter *limiter = login_rate_limiter(config);
    if (limiter != NULL && !philata_rate_limiter_allow(limiter,
                                      req->client_ip != NULL ? req->client_ip : "unknown",
                                      g_get_monotonic_time())) {
      g_free(u); g_free(p);
      set_html_response(r,429,philata_render_error_page(429, "请求过多", "登录尝试过于频繁，请稍后再试"));
      return;
    }
  }
  gboolean auth = FALSE; gchar *tok = NULL; GError *error = NULL;
  if (!philata_auth_authenticate_admin(config,u,p,&auth,&error) || !auth ||
      !philata_session_create_for_admin(config,u,&tok,&error)) {
    g_clear_error(&error); g_free(u); g_free(p); g_free(tok);
    set_html_response(r,401,philata_render_admin_login()); return;
  }
  set_redirect_response(r,303,"/admin");
  { gchar *cookie = build_session_cookie_value(config, tok, FALSE);
    set_response_header(r,"Set-Cookie",cookie); }
  g_free(u); g_free(p); g_free(tok);
}

void philata_handler_share_post(const PhilataConfig *config, const PhilataHttpRequest *req,
                                     PhilataHttpResponse *r)
{
  const gchar *tok = req->path + strlen("/share/");
  gchar *pw = request_form_value(req, "password");
  gboolean auth = FALSE; gint64 cid = 0; GError *error = NULL;
  PhilataCollection *col = NULL; GPtrArray *stamps = NULL;
  /* 分享链接密码暴力破解限流（§6）：按 token 令牌桶拦截。超限返回 429。
   * limiter 为 NULL（capacity<=0）时不禁用，直接放行。 */
  if (config && tok[0]) {
    PhilataRateLimiter *limiter = share_rate_limiter(config);
    if (limiter != NULL && !philata_rate_limiter_allow(limiter, tok,
                                      g_get_monotonic_time())) {
      g_free(pw);
      set_html_response(r,429,philata_render_error_page(429, "请求过多", "尝试过于频繁，请稍后再试"));
      return;
    }
  }
  if (config && tok[0] && pw &&
      philata_share_authenticate_collection_link(config,tok,pw,&auth,&cid,&error) && cid && auth &&
      philata_collection_get_by_id(config,cid,&col,&error) && col) {
    stamps = philata_stamp_list_for_collection(config,cid,&error);
    if (stamps) { set_html_response(r,200,philata_render_shared_collection_detail(col,stamps)); g_ptr_array_unref(stamps); }
    else { g_clear_error(&error); set_html_response(r,500,philata_render_error_page(500, "服务器错误", "服务器内部错误")); }
    philata_collection_free(col);
  } else if (cid) {
    g_clear_error(&error); set_html_response(r,401,philata_render_share_password_form(req->path,"密码错误"));
  } else { g_clear_error(&error); set_html_response(r,404,philata_render_error_page(404, "未找到", "页面不存在")); }
  g_free(pw);
}

void philata_handler_admin_collection_create_post(const PhilataConfig *c, const PhilataHttpRequest *q, PhilataHttpResponse *r, const gchar *csrf)
{ gchar*sl=request_form_value(q,"slug"),*ti=request_form_value(q,"title"),*de=request_form_value(q,"description");GError*E=NULL;
  if(!sl||!ti||!philata_collection_create(c,sl,ti,de?de:"",request_checkbox_enabled(q,"is_public"),NULL,&E))
  {const gchar*m=E?E->message:"invalid";
   set_html_response(r,(E&&g_error_matches(E,PHILATA_COLLECTION_ERROR,PHILATA_COLLECTION_ERROR_ALREADY_EXISTS))?409:400,
     philata_render_admin_collection_form(m,sl,ti,de,request_checkbox_enabled(q,"is_public"),csrf));g_clear_error(&E);}
  else set_redirect_response(r,303,"/admin");g_free(sl);g_free(ti);g_free(de);}

void philata_handler_admin_restore_post(const PhilataConfig *c, const PhilataHttpRequest *q, PhilataHttpResponse *r, const gchar *id_text)
{ (void)q; guint64 rid; gboolean R; GError *E=NULL;
  if(!philata_input_parse_uint64(id_text,&rid,&E)||!philata_collection_restore_revision(c,(gint64)rid,&R,&E))
  {g_clear_error(&E);set_html_response(r,400,philata_render_error_page(400, "请求无效", "请求参数无效"));}
  else set_redirect_response(r,303,"/admin");}

void philata_handler_admin_shares_post(const PhilataConfig *c, const PhilataHttpRequest *q, PhilataHttpResponse *r, const gchar *slug, const gchar *csrf)
{ PhilataCollection *col=NULL; gchar *pw=request_form_value(q,"password"),*tok=NULL; gchar *days_text=request_form_value(q,"valid_days"); gchar *expires_at=NULL; GError *E=NULL;
  if(days_text&&days_text[0]){ guint64 days=0; if(philata_input_parse_uint64(days_text,&days,NULL)&&days>0){ GDateTime *now=g_date_time_new_now_utc(); GDateTime *exp=g_date_time_add_days(now,(gint)days); expires_at=g_date_time_format(exp,"%Y-%m-%d %H:%M:%S"); g_date_time_unref(now); g_date_time_unref(exp); } }
  if(c&&philata_collection_get_by_slug(c,slug,&col,&E)&&col&&pw&&philata_share_create_collection_link(c,col->id,pw,expires_at,&tok,&E)&&tok)
  {gchar *p=g_strdup_printf("/share/%s",tok);set_html_response(r,200,philata_render_admin_share_created(col,p));g_free(p);}
  else{const gchar*m=E?E->message:"invalid";if(col)set_html_response(r,400,philata_render_admin_share_form(col,m,csrf));
  else set_html_response(r,404,philata_render_error_page(404, "未找到", "页面不存在"));g_clear_error(&E);}
  philata_collection_free(col);g_free(pw);g_free(tok);g_free(days_text);g_free(expires_at);}

void philata_handler_admin_update_post(const PhilataConfig *c, const PhilataHttpRequest *q, PhilataHttpResponse *r, const gchar *slug, const gchar *csrf)
{ gchar*ns=request_form_value(q,"slug"),*ti=request_form_value(q,"title"),*de=request_form_value(q,"description");
  gboolean up=FALSE;PhilataCollection*col=NULL;GError*E=NULL;
  if(c&&philata_collection_get_by_slug(c,slug,&col,&E)&&col&&ns&&ti&&
     philata_collection_update(c,slug,ns,ti,de?de:"",request_checkbox_enabled(q,"is_public"),&up,&E)&&up){set_redirect_response(r,303,"/admin");}
  else{const gchar*m=E?E->message:"invalid";
    if(!col&&c){g_clear_error(&E);set_html_response(r,404,philata_render_error_page(404, "未找到", "页面不存在"));}
    else{if(col){g_free(col->slug);col->slug=g_strdup(ns?ns:"");g_free(col->title);col->title=g_strdup(ti?ti:"");g_free(col->description);col->description=g_strdup(de?de:"");col->is_public=request_checkbox_enabled(q,"is_public");}
    set_html_response(r,(E&&g_error_matches(E,PHILATA_COLLECTION_ERROR,PHILATA_COLLECTION_ERROR_ALREADY_EXISTS))?409:400,
      philata_render_admin_collection_edit_form(col,NULL,m,csrf));g_clear_error(&E);}}
  philata_collection_free(col);g_free(ns);g_free(ti);g_free(de);}

void philata_handler_admin_delete_post(const PhilataConfig *c, const PhilataHttpRequest *q, PhilataHttpResponse *r, const gchar *slug)
{ (void)q;PhilataCollection*col=NULL;GPtrArray*st=NULL;gboolean del=FALSE;GError*E=NULL;
  if(c&&philata_collection_get_by_slug(c,slug,&col,&E)&&col){st=philata_stamp_list_for_collection(c,col->id,&E);g_clear_error(&E);}else g_clear_error(&E);
  if(!philata_collection_delete(c,slug,&del,&E)){g_clear_error(&E);set_html_response(r,500,philata_render_error_page(500, "服务器错误", "服务器内部错误"));}
  else{if(del&&st)for(guint i=0;i<st->len;i++){PhilataStamp*s=g_ptr_array_index(st,i);if(s&&s->image_path&&s->image_path[0]){gchar*ap=philata_storage_absolute_path(c,s->image_path);if(ap){g_remove(ap);g_free(ap);}}}set_redirect_response(r,303,"/admin");}
  if(st)g_ptr_array_unref(st);philata_collection_free(col);}

void philata_handler_admin_logout_post(const PhilataConfig *c, const PhilataHttpRequest *q, PhilataHttpResponse *r, const gchar *csrf)
{ (void)q;GError*E=NULL;if(!philata_session_revoke(c,csrf,&E)){g_clear_error(&E);set_html_response(r,500,philata_render_error_page(500, "服务器错误", "服务器内部错误"));return;}
  set_redirect_response(r,303,"/admin/login");set_response_header(r,"Set-Cookie",build_session_cookie_value(c,NULL,TRUE));}

void philata_handler_admin_stamp_create_post(const PhilataConfig *c, const PhilataHttpRequest *q, PhilataHttpResponse *r, const gchar *csrf)
{ gchar*sl=request_form_value(q,"collection_slug"),*ti=request_form_value(q,"title"),*de=request_form_value(q,"description"),*ip=NULL;PhilataCollection*col=NULL;
  PhilataHttpUpload*up=request_file_value(q,"image");GError*E=NULL;
  if(!sl||!ti){g_free(sl);g_free(ti);g_free(de);set_html_response(r,400,philata_render_error_page(400, "请求无效", "请求参数无效"));return;}
  if(!philata_collection_get_by_slug(c,sl,&col,&E)||!col){g_clear_error(&E);g_free(sl);g_free(ti);g_free(de);philata_collection_free(col);
    set_html_response(r,404,philata_render_error_page(404, "收藏不存在", "找不到该收藏"));return;}
  if(up&&up->data&&up->data->len>0){if(!philata_storage_store_image(c,up->filename?up->filename:"",up->data->data,up->data->len,&ip,&E)){g_clear_error(&E);g_free(ip);ip=NULL;}}
  if(philata_stamp_create(c,col->id,ti,de?de:"",ip?ip:"",NULL,&E))set_redirect_response(r,303,g_strdup_printf("/admin/collections/%s/stamps/new",sl));
  else{const gchar*m=E?E->message:"invalid";set_html_response(r,400,philata_render_admin_stamp_form(col,m,ti,de,ip,csrf));g_clear_error(&E);}
  philata_collection_free(col);g_free(sl);g_free(ti);g_free(de);g_free(ip);}

void philata_handler_admin_tag_create_post(const PhilataConfig *c, const PhilataHttpRequest *q, PhilataHttpResponse *r, const gchar *id_text, const gchar *csrf)
{ guint64 sid=0;PhilataStamp*st=NULL;gchar*cat=request_form_value(q,"category"),*val=request_form_value(q,"value");GError*E=NULL;
  if(!philata_input_parse_uint64(id_text,&sid,&E)||!c||!philata_stamp_get_by_id(c,(gint64)sid,&st,&E)||!st)
  {g_clear_error(&E);philata_stamp_free(st);g_free(cat);g_free(val);set_html_response(r,404,philata_render_error_page(404, "未找到", "页面不存在"));return;}
  if(!cat||!val){g_free(cat);g_free(val);philata_stamp_free(st);set_html_response(r,400,philata_render_error_page(400, "请求无效", "请求参数无效"));return;}
  if(philata_tag_attach_to_stamp(c,(gint64)sid,cat,val,NULL,&E))set_redirect_response(r,303,g_strdup_printf("/admin/stamps/%s/tags/new",id_text));
  else{const gchar*m=E?E->message:"invalid";set_html_response(r,400,philata_render_admin_tag_form(st,m,cat,val,csrf));g_clear_error(&E);}
  philata_stamp_free(st);g_free(cat);g_free(val);}

/* 推导默认备份目录：storage_root_dir 的同级 backups 目录（§9.1）。
 * 例如 storage_root_dir=/var/lib/philata/storage → /var/lib/philata/backups。
 * storage_root_dir 未配置时回退到相对路径 "backups"。 */
static gchar *
admin_backup_dir(const PhilataConfig *config)
{
  if (config != NULL && config->storage_root_dir != NULL && config->storage_root_dir[0] != '\0') {
    gchar *parent = g_path_get_dirname(config->storage_root_dir);
    gchar *dir = g_build_filename(parent, "backups", NULL);
    g_free(parent);
    return dir;
  }
  return g_strdup("backups");
}

/* /admin/backup GET（§9.1）：受 backup.enabled 开关 + 管理员认证保护。
 * 开关关闭时返回 403 提示；开启时渲染备份页（显示目录 + 立即备份按钮）。 */
void philata_handler_admin_backup_get(const PhilataConfig *c, const PhilataHttpRequest *q, PhilataHttpResponse *r)
{
  gchar *csrf = NULL;
  gchar *backup_dir = NULL;

  (void)q;
  if (c == NULL || !c->backup_enabled) {
    set_html_response(r, 403, philata_render_error_page(403, "备份未启用",
                     "备份功能未启用。请在配置中设置 backup.enabled = true 后重启服务。"));
    return;
  }
  csrf = g_strdup(request_cookie_value(q, "philata_session"));
  /* csrf_token 取自会话 cookie 的后半段（见 session 模块）；render 仅用于表单隐藏字段。 */
  {
    gchar *session_token = NULL;
    gchar *csrf_token = NULL;
    GError *E = NULL;
    if (csrf != NULL &&
        philata_session_split_cookie_value(csrf, &session_token, &csrf_token, &E)) {
      g_free(csrf);
      g_free(session_token); /* GET 页面仅需 csrf_token，session_token 丢弃 */
      csrf = csrf_token;
    } else {
      g_clear_error(&E);
      g_free(session_token);
      g_free(csrf_token);
      g_free(csrf);
      csrf = NULL;
    }
  }
  backup_dir = admin_backup_dir(c);
  set_html_response(r, 200, philata_render_admin_backup(TRUE, backup_dir, NULL, FALSE, csrf));
  g_free(csrf);
  g_free(backup_dir);
}

/* /admin/backup POST（§9.1）：受 backup.enabled 开关 + 管理员认证 + CSRF 校验保护。
 * 调用 philata_backup_create 写入默认备份目录，回显成功/失败。CSRF 由路由层校验。 */
void philata_handler_admin_backup_post(const PhilataConfig *c, const PhilataHttpRequest *q, PhilataHttpResponse *r, const gchar *csrf)
{
  gchar *backup_dir = NULL;
  GError *E = NULL;

  if (c == NULL || !c->backup_enabled) {
    set_html_response(r, 403, philata_render_error_page(403, "备份未启用",
                     "备份功能未启用。请在配置中设置 backup.enabled = true 后重启服务。"));
    return;
  }
  (void)q;
  backup_dir = admin_backup_dir(c);
  if (philata_backup_create(c, backup_dir, &E)) {
    gchar *msg = g_strdup_printf("备份已写入 %s", backup_dir);
    set_html_response(r, 200, philata_render_admin_backup(TRUE, backup_dir, msg, TRUE, csrf));
    g_free(msg);
  } else {
    const gchar *emsg = E != NULL ? E->message : "备份失败";
    set_html_response(r, 500, philata_render_admin_backup(TRUE, backup_dir, emsg, FALSE, csrf));
    g_clear_error(&E);
  }
  g_free(backup_dir);
}

/* /admin/settings GET（§3 可配置化）：管理员可改网站标题与图标，预填当前值。 */
void philata_handler_admin_settings_get(const PhilataConfig *c, const PhilataHttpRequest *q, PhilataHttpResponse *r)
{
  gchar *title = NULL;
  gchar *icon = NULL;

  philata_settings_get(c, "site_title", &title, NULL);
  philata_settings_get(c, "site_icon", &icon, NULL);
  /* csrf_token 用整段会话 cookie 值（与其他管理表单一致，POST 路由按整串校验）。 */
  set_html_response(r, 200, philata_render_admin_settings(NULL, FALSE, title, icon,
                                                          request_cookie_value(q, "philata_session")));
  g_free(title);
  g_free(icon);
}

/* /admin/settings POST：保存标题与（可选）上传的图标，并刷新引擎品牌缓存使其立即生效。
 * CSRF 由路由层校验。图标上传复用 storage（仅在本次提交了文件时更新）。 */
void philata_handler_admin_settings_post(const PhilataConfig *c, const PhilataHttpRequest *q, PhilataHttpResponse *r, const gchar *csrf)
{
  gchar *title = request_form_value(q, "site_title");
  GPtrArray *uploads = request_file_values(q, "site_icon");
  gchar *icon = NULL;
  GError *E = NULL;

  philata_settings_get(c, "site_icon", &icon, NULL);

  if (title != NULL) {
    philata_settings_set(c, "site_title", title, NULL);
  }

  if (uploads != NULL && uploads->len > 0) {
    PhilataHttpUpload *up = g_ptr_array_index(uploads, 0);
    if (up != NULL && up->data != NULL && up->data->len > 0) {
      gchar *stored = NULL;
      if (philata_storage_store_image(c, up->filename, up->data->data, up->data->len, &stored, &E)) {
        g_free(icon);
        icon = stored;
        philata_settings_set(c, "site_icon", icon, NULL);
      } else {
        g_clear_error(&E);
      }
    }
  }

  {
    gchar *new_title = NULL;
    philata_settings_get(c, "site_title", &new_title, NULL);
    philata_render_set_branding(new_title, icon);
    g_free(new_title);
  }

  (void) csrf;
  set_html_response(r, 200, philata_render_admin_settings(NULL, TRUE, title, icon,
                                                          request_cookie_value(q, "philata_session")));
  g_free(title);
  g_free(icon);
}

/* 邮票编辑页 GET：标题/描述 + 当前标签(可移除) + EXIF/删除入口。 */
void philata_handler_admin_stamp_edit_get(const PhilataConfig *c, const PhilataHttpRequest *q, PhilataHttpResponse *r, gint64 stamp_id)
{
  PhilataStamp *stamp = NULL;
  GPtrArray *tags = NULL;
  if (c != NULL && philata_stamp_get_by_id(c, stamp_id, &stamp, NULL) && stamp != NULL) {
    tags = philata_tag_list_for_stamp(c, stamp_id, NULL);
    set_html_response(r, 200, philata_render_admin_stamp_edit_form(stamp, tags,
      request_cookie_value(q, "philata_session")));
    if (tags != NULL) g_ptr_array_unref(tags);
    philata_stamp_free(stamp);
  } else {
    set_html_response(r, 404, philata_render_error_page(404, "未找到", "页面不存在"));
  }
}

/* 邮票更新 POST：保存标题/描述，重定向回编辑页。CSRF 由路由层校验。 */
void philata_handler_admin_stamp_update_post(const PhilataConfig *c, const PhilataHttpRequest *q, PhilataHttpResponse *r, gint64 stamp_id, const gchar *csrf)
{
  gchar *title = request_form_value(q, "title");
  gchar *description = request_form_value(q, "description");
  GError *e = NULL;
  (void) csrf;
  if (title != NULL && philata_stamp_update(c, stamp_id, title, description != NULL ? description : "", &e)) {
    gchar *loc = g_strdup_printf("/admin/stamps/%" G_GINT64_FORMAT "/edit", stamp_id);
    set_redirect_response(r, 303, loc);
    g_free(loc);
  } else {
    g_clear_error(&e);
    set_html_response(r, 400, philata_render_error_page(400, "无效输入", "标题不能为空"));
  }
  g_free(title);
  g_free(description);
}

/* 邮票删除 POST：删除后重定向回所属收藏的编辑页。CSRF 由路由层校验。 */
void philata_handler_admin_stamp_delete_post(const PhilataConfig *c, const PhilataHttpRequest *q, PhilataHttpResponse *r, gint64 stamp_id, const gchar *csrf)
{
  PhilataStamp *stamp = NULL;
  PhilataCollection *col = NULL;
  gchar *loc = NULL;
  (void) q;
  (void) csrf;
  if (c != NULL && philata_stamp_get_by_id(c, stamp_id, &stamp, NULL) && stamp != NULL) {
    if (philata_collection_get_by_id(c, stamp->collection_id, &col, NULL) && col != NULL) {
      loc = g_strdup_printf("/admin/collections/%s/edit", col->slug != NULL ? col->slug : "");
      philata_collection_free(col);
    }
    philata_stamp_free(stamp);
  }
  philata_stamp_delete(c, stamp_id, NULL);
  set_redirect_response(r, 303, loc != NULL ? loc : "/admin");
  g_free(loc);
}

/* 邮票 EXIF 编辑页 GET（此前仅 POST，缺 GET 入口）。 */
void philata_handler_admin_stamp_exif_get(const PhilataConfig *c, const PhilataHttpRequest *q, PhilataHttpResponse *r, gint64 stamp_id)
{
  PhilataStamp *stamp = NULL;
  if (c != NULL && philata_stamp_get_by_id(c, stamp_id, &stamp, NULL) && stamp != NULL) {
    set_html_response(r, 200, philata_render_admin_stamp_exif_form(stamp,
      request_cookie_value(q, "philata_session")));
    philata_stamp_free(stamp);
  } else {
    set_html_response(r, 404, philata_render_error_page(404, "未找到", "页面不存在"));
  }
}

/* 移除邮票标签 POST：表单含 category/value。CSRF 由路由层校验。 */
void philata_handler_admin_tag_remove_post(const PhilataConfig *c, const PhilataHttpRequest *q, PhilataHttpResponse *r, gint64 stamp_id, const gchar *csrf)
{
  gchar *category = request_form_value(q, "category");
  gchar *value = request_form_value(q, "value");
  gchar *loc = g_strdup_printf("/admin/stamps/%" G_GINT64_FORMAT "/edit", stamp_id);
  (void) csrf;
  if (category != NULL && value != NULL) {
    philata_tag_detach_from_stamp(c, stamp_id, category, value, NULL);
  }
  set_redirect_response(r, 303, loc);
  g_free(category);
  g_free(value);
  g_free(loc);
}

/* 分享链接列表页 GET：列出某收藏的分享链接。 */
void philata_handler_admin_share_list_get(const PhilataConfig *c, const PhilataHttpRequest *q, PhilataHttpResponse *r, const gchar *slug)
{
  PhilataCollection *col = NULL;
  GPtrArray *links = NULL;
  if (c != NULL && philata_collection_get_by_slug(c, slug, &col, NULL) && col != NULL) {
    philata_share_list_for_collection(c, col->id, &links, NULL);
    set_html_response(r, 200, philata_render_admin_share_list(slug, links,
      request_cookie_value(q, "philata_session")));
    if (links != NULL) g_ptr_array_unref(links);
    philata_collection_free(col);
  } else {
    set_html_response(r, 404, philata_render_error_page(404, "未找到", "页面不存在"));
  }
}

/* 撤销分享链接 POST：撤销后重定向回分享列表。CSRF 由路由层校验。 */
void philata_handler_admin_share_revoke_post(const PhilataConfig *c, const PhilataHttpRequest *q, PhilataHttpResponse *r, const gchar *slug, const gchar *token, const gchar *csrf)
{
  gchar *loc = g_strdup_printf("/admin/collections/%s/shares", slug != NULL ? slug : "");
  (void) q;
  (void) csrf;
  if (token != NULL) {
    philata_share_revoke(c, token, NULL);
  }
  set_redirect_response(r, 303, loc);
  g_free(loc);
}
