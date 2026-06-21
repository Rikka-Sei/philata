[% include "partials/header.html.tpl" %]
<section>
  <h2>为 [[ collection.title ]] 新建邮票</h2>
[% if page.error_message %]  <p>[[ page.error_message ]]</p>
[% endif %]  <form action="/admin/stamps" method="post" enctype="multipart/form-data">
    <input type="hidden" name="csrf_token" value="[[ page.csrf_token ]]">
    <input type="hidden" name="collection_slug" value="[[ collection.slug ]]">
    <label>标题<input type="text" name="title" value="[[ page.form.title ]]"></label>
    <label>描述<textarea name="description">[[ page.form.description ]]</textarea></label>
    <label>图片文件（可多选批量导入）<input type="file" name="image" multiple></label>
    <button type="submit">创建邮票</button>
  </form>
</section>
[% include "partials/footer.html.tpl" %]
