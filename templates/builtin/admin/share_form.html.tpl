[% include "partials/header.html.tpl" %]
<p class="eyebrow">管理</p>
<h1>创建分享链接</h1>
<p class="lede">为「[[ collection.title ]]」生成密码保护的分享链接。</p>
[% if page.error_message %]<div class="notice error">[[ page.error_message ]]</div>
[% endif %]<form class="stack" action="/admin/collections/[[ collection.slug ]]/shares" method="post">
  <input type="hidden" name="csrf_token" value="[[ page.csrf_token ]]">
  <label for="password">分享密码（必填）</label>
  <input type="password" id="password" name="password" required>
  <label for="valid_days">有效天数（留空表示永久）</label>
  <input type="number" id="valid_days" name="valid_days" min="1">
  <div class="actions"><button type="submit">创建分享链接</button></div>
</form>
[% include "partials/footer.html.tpl" %]
