[% include "partials/header.html.tpl" %]
<p class="eyebrow">管理</p>
<h1>修订历史</h1>
<p class="lede">[[ collection.title ]] 的版本修订与恢复。</p>
<p><a class="btn-ghost" href="/admin/collections/[[ collection.slug ]]/edit">返回编辑</a></p>
<h2>修订记录</h2>
<ul class="stack-list">
[% for item in revisions %]  <li>
    <h3>[[ item.title ]]</h3>
    <p class="meta">[[ item.revision_action ]] · [[ item.recorded_at ]] · [[ item.slug ]]</p>
[% if item.description %]    <p>[[ item.description ]]</p>
[% endif %]    <form action="/admin/collection-revisions/[[ item.id ]]/restore" method="post"><input type="hidden" name="csrf_token" value="[[ page.csrf_token ]]"><button class="btn-ghost" type="submit">恢复此版本</button></form>
  </li>
[% endfor %]</ul>
[% include "partials/footer.html.tpl" %]
