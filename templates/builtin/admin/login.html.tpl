[% include "partials/header.html.tpl" %]
<section>
  <h2>[[ page.heading ]]</h2>
  <form action="/admin/login" method="post">
    <label>用户名<input type="text" name="username"></label>
    <label>密码<input type="password" name="password"></label>
    <button type="submit">登录</button>
  </form>
</section>
[% include "partials/footer.html.tpl" %]
