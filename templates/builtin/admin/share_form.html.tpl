[% include "partials/header.html.tpl" %]
<section>
  <h2>为 [[ collection.title ]] 创建分享链接</h2>
[% if page.error_message %]  <p>[[ page.error_message ]]</p>
[% endif %]  <form action="/admin/collections/[[ collection.slug ]]/shares" method="post">
    <input type="hidden" name="csrf_token" value="[[ page.csrf_token ]]">
    <label>分享密码<input type="password" name="password"></label>
    <label>有效天数（留空表示永久）<input type="number" name="valid_days" min="1"></label>
    <button type="submit">创建分享链接</button>
  </form>
</section>
[% include "partials/footer.html.tpl" %]
