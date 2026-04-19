[% include "partials/header.html.tpl" %]
<section>
  <h2>为 [[ stamp.title ]] 添加标签</h2>
[% if page.error_message %]  <p>[[ page.error_message ]]</p>
[% endif %]  <form action="/admin/stamps/[[ stamp.id ]]/tags" method="post">
    <input type="hidden" name="csrf_token" value="[[ page.csrf_token ]]">
    <label>分类<input type="text" name="category" value="[[ page.form.category ]]"></label>
    <label>值<input type="text" name="value" value="[[ page.form.value ]]"></label>
    <button type="submit">添加标签</button>
  </form>
</section>
[% include "partials/footer.html.tpl" %]
