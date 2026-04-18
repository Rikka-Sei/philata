#include "philatelist/render.h"

static gchar *
render_page(const gchar *title,
            const gchar *body)
{
  return g_strdup_printf(
    "<!DOCTYPE html>\n"
    "<html lang=\"zh-CN\">\n"
    "<head>\n"
    "  <meta charset=\"utf-8\">\n"
    "  <meta name=\"viewport\" content=\"width=device-width, initial-scale=1\">\n"
    "  <title>%s</title>\n"
    "</head>\n"
    "<body>\n"
    "  <header>\n"
    "    <h1>Philatelist</h1>\n"
    "    <nav>\n"
    "      <a href=\"/\">首页</a>\n"
    "      <a href=\"/collections\">收藏</a>\n"
    "      <a href=\"/admin/login\">管理登录</a>\n"
    "    </nav>\n"
    "  </header>\n"
    "  <main>%s</main>\n"
    "</body>\n"
    "</html>\n",
    title,
    body);
}

gchar *
philatelist_render_escape_html(const gchar *raw)
{
  if (raw == NULL) {
    return g_strdup("");
  }

  return g_markup_escape_text(raw, -1);
}

gchar *
philatelist_render_public_homepage(void)
{
  return render_page("Philatelist",
                     "<section><h2>公开收藏</h2><p>浏览按主题整理的邮票收藏。</p></section>");
}

gchar *
philatelist_render_collection_listing(void)
{
  return render_page("Collections",
                     "<section><h2>收藏列表</h2><ul><li>示例收藏将在这里显示。</li></ul></section>");
}

gchar *
philatelist_render_admin_login(void)
{
  return render_page("Admin Login",
                     "<section><h2>管理登录</h2>"
                     "<form action=\"/admin/login\" method=\"post\">"
                     "<label>用户名<input type=\"text\" name=\"username\"></label>"
                     "<label>密码<input type=\"password\" name=\"password\"></label>"
                     "<button type=\"submit\">登录</button>"
                     "</form></section>");
}
