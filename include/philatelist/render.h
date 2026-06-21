#ifndef PHILATELIST_RENDER_H
#define PHILATELIST_RENDER_H

#include <glib.h>

#include "philatelist/collection.h"
#include "philatelist/config.h"
#include "philatelist/i18n.h"
#include "philatelist/search.h"
#include "philatelist/stamp.h"
#include "philatelist/tag.h"

G_BEGIN_DECLS

gboolean philatelist_render_configure(const PhilatelistConfig *config,
                                      GError **error);

void philatelist_render_shutdown(void);

/* 注入全局翻译目录（应用启动时设置；NULL 表示不翻译，回退到 UI 键名）。 */
void philatelist_render_set_i18n(PhilatelistI18n *i18n);
/* 设置本线程当前请求选定的 locale（HTTP 处理线程每请求调用）。 */
void philatelist_render_set_request_locale(const gchar *locale);
/* 依据请求的 Accept-Language 头协商并设置本线程 locale（封装协商，无需暴露 i18n）。 */
void philatelist_render_apply_request_locale(const gchar *accept_language);

/* 渲染主题样式表（partials/theme.css.tpl，不转义；供 /assets/theme.css 路由）。 */
gchar *philatelist_render_theme_css(void);

gchar *philatelist_render_public_homepage(void);
gchar *philatelist_render_collection_listing(void);
gchar *philatelist_render_public_homepage_with_collections(const GPtrArray *collections,
                                                           const GPtrArray *tags);
gchar *philatelist_render_collection_listing_with_items(const GPtrArray *collections);
gchar *philatelist_render_collection_detail(const PhilatelistCollection *collection);
gchar *philatelist_render_collection_detail_with_stamps(const PhilatelistCollection *collection,
                                                        const GPtrArray *stamps);
gchar *philatelist_render_admin_login(void);
gchar *philatelist_render_admin_dashboard(const GPtrArray *collections,
                                          const gchar *csrf_token);
gchar *philatelist_render_admin_collection_form(const gchar *error_message,
                                                const gchar *slug,
                                                const gchar *title,
                                                const gchar *description,
                                                gboolean is_public,
                                                const gchar *csrf_token);
gchar *philatelist_render_admin_collection_edit_form(const PhilatelistCollection *collection,
                                                     const gchar *error_message,
                                                     const gchar *csrf_token);
gchar *philatelist_render_admin_collection_history(const PhilatelistCollection *collection,
                                                   const GPtrArray *revisions,
                                                   const gchar *csrf_token);
gchar *philatelist_render_admin_share_form(const PhilatelistCollection *collection,
                                           const gchar *error_message,
                                           const gchar *csrf_token);
gchar *philatelist_render_admin_share_created(const PhilatelistCollection *collection,
                                              const gchar *share_path);
gchar *philatelist_render_admin_stamp_form(const PhilatelistCollection *collection,
                                           const gchar *error_message,
                                           const gchar *title,
                                           const gchar *description,
                                           const gchar *image_path,
                                           const gchar *csrf_token);
gchar *philatelist_render_admin_stamp_exif_form(const PhilatelistStamp *stamp,
                                                const gchar *csrf_token);
gchar *philatelist_render_admin_tag_form(const PhilatelistStamp *stamp,
                                         const gchar *error_message,
                                         const gchar *category,
                                         const gchar *value,
                                         const gchar *csrf_token);
gchar *philatelist_render_tag_listing(const GPtrArray *tags);
gchar *philatelist_render_tag_detail(const PhilatelistTag *tag,
                                     const GPtrArray *stamps);
gchar *philatelist_render_search_results(const PhilatelistSearchResults *results);
gchar *philatelist_render_gemini_homepage(void);
gchar *philatelist_render_gemini_collection_listing(void);
gchar *philatelist_render_gemini_collection_listing_with_items(const GPtrArray *collections);
gchar *philatelist_render_gemini_collection_detail(const PhilatelistCollection *collection);
gchar *philatelist_render_gemini_collection_detail_with_stamps(const PhilatelistCollection *collection,
                                                               const GPtrArray *stamps);
gchar *philatelist_render_stamp_detail(const PhilatelistCollection *collection,
                                       const PhilatelistStamp *stamp,
                                       const GPtrArray *comments);
gchar *philatelist_render_admin_comments(const GPtrArray *comments,
                                         const gchar *csrf_token);
gchar *philatelist_render_share_password_form(const gchar *share_path,
                                              const gchar *error_message);
gchar *philatelist_render_shared_collection_detail(const PhilatelistCollection *collection,
                                                   const GPtrArray *stamps);
gchar *philatelist_render_gemini_stamp_detail(const PhilatelistCollection *collection,
                                              const PhilatelistStamp *stamp);
gchar *philatelist_render_gemini_tag_listing(const GPtrArray *tags);
gchar *philatelist_render_gemini_tag_detail(const PhilatelistTag *tag,
                                            const GPtrArray *stamps);
gchar *philatelist_render_gemini_search_results(const PhilatelistSearchResults *results);
gchar *philatelist_render_gemini_stamp_listing(void);
gchar *philatelist_render_admin_backup(gboolean backup_enabled,
                                       const gchar *backup_dir,
                                       const gchar *message,
                                       gboolean success,
                                       const gchar *csrf_token);
gchar *philatelist_render_error_page(guint status_code, const gchar *title, const gchar *message);

G_END_DECLS

#endif
