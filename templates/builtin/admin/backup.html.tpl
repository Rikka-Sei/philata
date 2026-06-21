[% include "partials/header.html.tpl" %]
<p class="eyebrow">管理</p>
<h1>备份</h1>
<p class="lede">管理数据库与文件的本地备份。</p>
[% if page.message %]<div class="notice">[[ page.message ]]</div>
[% endif %]<h2>状态</h2>
<dl class="facts">
  <div><dt>备份功能</dt><dd>[% if page.backup_enabled %]已启用[% endif %]</dd></div>
  <div><dt>备份目录</dt><dd>[[ page.backup_dir ]]</dd></div>
</dl>
[% if page.backup_enabled %]<form action="/admin/backup" method="post">
  <input type="hidden" name="csrf_token" value="[[ page.csrf_token ]]">
  <div class="actions"><button type="submit">立即备份</button></div>
</form>
[% endif %][% include "partials/footer.html.tpl" %]
