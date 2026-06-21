[% include "partials/header.html.tpl" %]
<p class="eyebrow">管理</p>
<h1>为 [[ stamp.title ]] 添加标签</h1>
[% if page.error_message %]<div class="notice error">[[ page.error_message ]]</div>
[% endif %]<form class="stack" action="/admin/stamps/[[ stamp.id ]]/tags" method="post">
  <input type="hidden" name="csrf_token" value="[[ page.csrf_token ]]">
  <label>分类<input type="text" name="category" value="[[ page.form.category ]]"></label>
  <label>值<input type="text" name="value" value="[[ page.form.value ]]"></label>
  <button type="submit">添加标签</button>
</form>
[% include "partials/footer.html.tpl" %]
