[% include "partials/header.html.tpl" %]
<p class="eyebrow">管理</p>
<h1>站点设置</h1>
[% if error_message %]<div class="notice error">[[ error_message ]]</div>
[% endif %][% if saved %]<div class="notice">设置已保存。</div>
[% endif %]<form class="stack" action="/admin/settings" method="post" enctype="multipart/form-data">
  <input type="hidden" name="csrf_token" value="[[ csrf_token ]]">
  <label>网站标题
    <input type="text" name="site_title" value="[[ settings.title ]]">
  </label>
  <label>网站图标（图片文件，留空则保持不变）
    <input type="file" name="site_icon" accept="image/*">
  </label>
[% if settings.icon %]  <p class="meta">当前图标：[[ settings.icon ]]</p>
[% endif %]  <div class="actions"><button type="submit">保存</button></div>
</form>
[% include "partials/footer.html.tpl" %]
