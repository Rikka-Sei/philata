[% include "partials/header.html.tpl" %]
<section>
  <h2>管理面板</h2>
  <p><a href="/admin/collections/new">新建收藏</a></p>
  <form action="/admin/logout" method="post">
    <input type="hidden" name="csrf_token" value="[[ page.csrf_token ]]">
    <button type="submit">退出登录</button>
  </form>
  <ul>
[% for item in collections %]    <li>[[ item.title ]] ([[ item.slug ]])</li>
[% endfor %]  </ul>
</section>
[% include "partials/footer.html.tpl" %]
