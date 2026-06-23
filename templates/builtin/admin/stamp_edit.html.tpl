[% include "partials/header.html.tpl" %]
<p class="eyebrow">管理</p>
<h1>编辑邮票</h1>
[% if stamp.image_path %]<figure class="stamp-lead"><img src="/media/[[ stamp.image_path ]]" alt="[[ stamp.title ]]" loading="lazy"></figure>
[% endif %]<form class="stack" action="/admin/stamps/[[ stamp.id ]]/update" method="post">
  <input type="hidden" name="csrf_token" value="[[ page.csrf_token ]]">
  <label>标题<input type="text" name="title" value="[[ stamp.title ]]"></label>
  <label>描述<textarea name="description">[[ stamp.description ]]</textarea></label>
  <button type="submit">保存修改</button>
</form>
<h2>标签</h2>
<ul class="stack-list">
[% for tag in tags %]  <li><span class="tag">[[ tag.category ]]:[[ tag.value ]]</span> <form action="/admin/stamps/[[ stamp.id ]]/tags/remove" method="post" class="inline-form"><input type="hidden" name="csrf_token" value="[[ page.csrf_token ]]"><input type="hidden" name="category" value="[[ tag.category ]]"><input type="hidden" name="value" value="[[ tag.value ]]"><button type="submit" class="btn-ghost">移除</button></form></li>
[% endfor %]</ul>
<div class="actions">
  <a class="btn-ghost" href="/admin/stamps/[[ stamp.id ]]/tags/new">添加标签</a>
  <a class="btn-ghost" href="/admin/stamps/[[ stamp.id ]]/exif">编辑 EXIF</a>
</div>
<form action="/admin/stamps/[[ stamp.id ]]/delete" method="post" class="actions">
  <input type="hidden" name="csrf_token" value="[[ page.csrf_token ]]">
  <button type="submit" class="btn-ghost">删除此邮票</button>
</form>
[% include "partials/footer.html.tpl" %]
