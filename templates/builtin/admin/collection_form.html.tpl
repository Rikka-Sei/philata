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
[% include "partials/footer.html.tpl" %]
