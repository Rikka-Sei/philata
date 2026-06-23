[% include "partials/header.html.tpl" %]
<p class="eyebrow">管理</p>
<h1>[[ page.heading ]]</h1>
<p class="lede">[[ page.summary ]]</p>
[% if page.error_message %]<div class="notice error">[[ page.error_message ]]</div>
[% endif %]<form class="stack" action="[[ page.form_action ]]" method="post">
  <input type="hidden" name="csrf_token" value="[[ page.csrf_token ]]">
  <label>Slug<input type="text" name="slug" value="[[ page.form.slug ]]"></label>
  <label>标题<input type="text" name="title" value="[[ page.form.title ]]"></label>
  <label>描述<textarea name="description">[[ page.form.description ]]</textarea></label>
  <div class="checkbox"><input type="checkbox" id="is_public" name="is_public" value="1" [% if page.form.is_public %]checked[% endif %]><label for="is_public">公开展示</label></div>
  <button type="submit">[[ page.submit_label ]]</button>
</form>
[% if page.is_edit %]<div class="actions">
  <a class="btn" href="/admin/collections/[[ page.slug ]]/stamps/new">新建邮票</a>
  <a class="btn-ghost" href="/admin/collections/[[ page.slug ]]/shares">分享链接</a>
  <a class="btn-ghost" href="/admin/collections/[[ page.slug ]]/history">修订历史</a>
</div>
<h2>邮票</h2>
<ul class="stamp-grid">
[% for item in stamps %]  <li><figure class="stamp-figure"><a href="/stamps/[[ item.id ]]">[% if item.image_path %]<img src="/media/[[ item.image_path ]]" alt="[[ item.title ]]" loading="lazy">[% endif %]</a><figcaption><a href="/admin/stamps/[[ item.id ]]/edit">[[ item.title ]]</a></figcaption></figure></li>
[% endfor %]</ul>
<form action="/admin/collections/[[ page.slug ]]/delete" method="post" class="actions">
  <input type="hidden" name="csrf_token" value="[[ page.csrf_token ]]">
  <button type="submit" class="btn-ghost">删除此收藏</button>
</form>
[% endif %]
[% include "partials/footer.html.tpl" %]
