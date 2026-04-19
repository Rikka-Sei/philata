[% include "partials/header.html.tpl" %]
<section>
  <h2>新建收藏</h2>
[% if page.error_message %]  <p>[[ page.error_message ]]</p>
[% endif %]  <form action="[[ page.form_action ]]" method="post">
    <input type="hidden" name="csrf_token" value="[[ page.csrf_token ]]">
    <label>Slug<input type="text" name="slug" value="[[ page.form.slug ]]"></label>
    <label>标题<input type="text" name="title" value="[[ page.form.title ]]"></label>
    <label>描述<textarea name="description">[[ page.form.description ]]</textarea></label>
    <label><input type="checkbox" name="is_public" value="1" [% if page.form.is_public %]checked[% endif %]> 公开展示</label>
    <button type="submit">[[ page.submit_label ]]</button>
  </form>
</section>
[% include "partials/footer.html.tpl" %]
