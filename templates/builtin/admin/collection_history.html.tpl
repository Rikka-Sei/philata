[% include "partials/header.html.tpl" %]
<section>
  <h2>[[ collection.title ]] 的修订历史</h2>
  <p><a href="/admin/collections/[[ collection.slug ]]/edit">返回编辑</a></p>
  <ul>
[% for item in revisions %]    <li>
      <p><strong>[[ item.revision_action ]]</strong> [[ item.recorded_at ]]</p>
      <p>Slug: [[ item.slug ]]</p>
      <p>标题: [[ item.title ]]</p>
[% if item.description %]      <p>描述: [[ item.description ]]</p>
[% endif %]      <form action="/admin/collection-revisions/[[ item.id ]]/restore" method="post">
        <input type="hidden" name="csrf_token" value="[[ page.csrf_token ]]">
        <button type="submit">restore</button>
      </form>
    </li>
[% endfor %]  </ul>
</section>
[% include "partials/footer.html.tpl" %]
