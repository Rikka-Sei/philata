#ifndef PHILATA_RENDER_H
#define PHILATA_RENDER_H

#include <glib.h>

#include "philata/collection.h"
#include "philata/config.h"
#include "philata/i18n.h"
#include "philata/search.h"
#include "philata/stamp.h"
#include "philata/tag.h"

G_BEGIN_DECLS

gboolean philata_render_configure(const PhilataConfig *config,
                                      GError **error);

void philata_render_shutdown(void);

/* 注入全局翻译目录（应用启动时设置；NULL 表示不翻译，回退到 UI 键名）。 */
void philata_render_set_i18n(PhilataI18n *i18n);
/* 设置本线程当前请求选定的 locale（HTTP 处理线程每请求调用）。 */
void philata_render_set_request_locale(const gchar *locale);
/* 依据请求的 Accept-Language 头协商并设置本线程 locale（封装协商，无需暴露 i18n）。 */
void philata_render_apply_request_locale(const gchar *accept_language);
/* 设置本请求是否已认证（管理员）：导航据此切换「管理登录/管理面板」入口。 */
void philata_render_set_request_authenticated(gboolean authenticated);
/* 注入站点品牌（标题/图标）：引擎渲染时据此输出；启动从 site_settings 加载、管理页保存后刷新。 */
void philata_render_set_branding(const gchar *title, const gchar *icon);

/* 渲染主题样式表（partials/theme.css.tpl，不转义；供 /assets/theme.css 路由）。 */
gchar *philata_render_theme_css(void);

gchar *philata_render_public_homepage(void);
gchar *philata_render_collection_listing(void);
gchar *philata_render_public_homepage_with_collections(const GPtrArray *collections,
                                                           const GPtrArray *tags);
gchar *philata_render_collection_listing_with_items(const GPtrArray *collections);
gchar *philata_render_collection_detail(const PhilataCollection *collection);
gchar *philata_render_collection_detail_with_stamps(const PhilataCollection *collection,
                                                        const GPtrArray *stamps);
gchar *philata_render_admin_login(void);
gchar *philata_render_admin_dashboard(const GPtrArray *collections,
                                          const gchar *csrf_token);
gchar *philata_render_admin_collection_form(const gchar *error_message,
                                                const gchar *slug,
                                                const gchar *title,
                                                const gchar *description,
                                                gboolean is_public,
                                                const gchar *csrf_token);
gchar *philata_render_admin_collection_edit_form(const PhilataCollection *collection,
                                                     const GPtrArray *stamps,
                                                     const gchar *error_message,
                                                     const gchar *csrf_token);
gchar *philata_render_admin_collection_history(const PhilataCollection *collection,
                                                   const GPtrArray *revisions,
                                                   const gchar *csrf_token);
gchar *philata_render_admin_share_form(const PhilataCollection *collection,
                                           const gchar *error_message,
                                           const gchar *csrf_token);
gchar *philata_render_admin_share_created(const PhilataCollection *collection,
                                              const gchar *share_path);
gchar *philata_render_admin_share_list(const gchar *collection_slug,
                                       const GPtrArray *links,
                                       const gchar *csrf_token);
gchar *philata_render_admin_stamp_form(const PhilataCollection *collection,
                                           const gchar *error_message,
                                           const gchar *title,
                                           const gchar *description,
                                           const gchar *image_path,
                                           const gchar *csrf_token);
gchar *philata_render_admin_stamp_exif_form(const PhilataStamp *stamp,
                                                const gchar *csrf_token);
gchar *philata_render_admin_stamp_edit_form(const PhilataStamp *stamp,
                                            const GPtrArray *tags,
                                            const gchar *csrf_token);
gchar *philata_render_admin_tag_form(const PhilataStamp *stamp,
                                         const gchar *error_message,
                                         const gchar *category,
                                         const gchar *value,
                                         const gchar *csrf_token);
gchar *philata_render_tag_listing(const GPtrArray *tags);
gchar *philata_render_tag_detail(const PhilataTag *tag,
                                     const GPtrArray *stamps);
gchar *philata_render_search_results(const PhilataSearchResults *results);
gchar *philata_render_gemini_homepage(void);
gchar *philata_render_gemini_collection_listing(void);
gchar *philata_render_gemini_collection_listing_with_items(const GPtrArray *collections);
gchar *philata_render_gemini_collection_detail(const PhilataCollection *collection);
gchar *philata_render_gemini_collection_detail_with_stamps(const PhilataCollection *collection,
                                                               const GPtrArray *stamps);
gchar *philata_render_stamp_detail(const PhilataCollection *collection,
                                       const PhilataStamp *stamp,
                                       const GPtrArray *comments);
gchar *philata_render_admin_comments(const GPtrArray *comments,
                                         const gchar *csrf_token);
gchar *philata_render_share_password_form(const gchar *share_path,
                                              const gchar *error_message);
gchar *philata_render_shared_collection_detail(const PhilataCollection *collection,
                                                   const GPtrArray *stamps);
gchar *philata_render_gemini_stamp_detail(const PhilataCollection *collection,
                                              const PhilataStamp *stamp);
gchar *philata_render_gemini_tag_listing(const GPtrArray *tags);
gchar *philata_render_gemini_tag_detail(const PhilataTag *tag,
                                            const GPtrArray *stamps);
gchar *philata_render_gemini_search_results(const PhilataSearchResults *results);
gchar *philata_render_gemini_stamp_listing(void);
gchar *philata_render_admin_backup(gboolean backup_enabled,
                                       const gchar *backup_dir,
                                       const gchar *message,
                                       gboolean success,
                                       const gchar *csrf_token);
gchar *philata_render_admin_settings(const gchar *error_message,
                                     gboolean saved,
                                     const gchar *current_title,
                                     const gchar *current_icon,
                                     const gchar *csrf_token);
gchar *philata_render_error_page(guint status_code, const gchar *title, const gchar *message);

G_END_DECLS

#endif
