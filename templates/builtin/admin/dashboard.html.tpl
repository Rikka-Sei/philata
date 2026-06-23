[% include "partials/header.html.tpl" %]
<p class="eyebrow">管理</p>
<h1>[[ page.heading ]]</h1>
<p class="lede">[[ page.summary ]]</p>
<div class="actions"><a class="btn" href="/admin/collections/new">新建收藏</a> <a class="btn-ghost" href="/admin/comments">评论审核</a> <a class="btn-ghost" href="/admin/settings">站点设置</a> <a class="btn-ghost" href="/admin/backup">备份</a></div>
<h2>收藏</h2>
<ul class="stack-list">
[% for item in collections %]  <li><a href="/admin/collections/[[ item.slug ]]/edit">[[ item.title ]]</a> <span class="meta">[[ item.slug ]]</span></li>
[% endfor %]</ul>
<form class="actions" action="/admin/logout" method="post">
  <input type="hidden" name="csrf_token" value="[[ page.csrf_token ]]">
  <button type="submit" class="btn-ghost">退出登录</button>
</form>
[% include "partials/footer.html.tpl" %]
