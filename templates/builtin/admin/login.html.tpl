[% include "partials/header.html.tpl" %]
<p class="eyebrow">管理</p>
<h1>[[ page.heading ]]</h1>
<p class="lede">[[ page.summary ]]</p>
<form class="stack" action="/admin/login" method="post">
  <label>用户名<input type="text" name="username"></label>
  <label>密码<input type="password" name="password"></label>
  <button type="submit">登录</button>
</form>
[% include "partials/footer.html.tpl" %]
