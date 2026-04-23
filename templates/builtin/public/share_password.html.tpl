[% include "partials/header.html.tpl" %]
<section>
  <h2>输入分享密码</h2>
[% if page.error_message %]  <p>[[ page.error_message ]]</p>
[% endif %]  <form action="[[ share.path ]]" method="post">
    <label>密码<input type="password" name="password"></label>
    <button type="submit">查看分享内容</button>
  </form>
</section>
[% include "partials/footer.html.tpl" %]
