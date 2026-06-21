[% include "partials/header.html.tpl" %]
<p class="eyebrow">受保护的分享</p>
<h1>输入访问密码</h1>
[% if page.error_message %]<div class="notice error">[[ page.error_message ]]</div>
[% endif %]<form class="stack" action="[[ share.path ]]" method="post">
  <label>密码<input type="password" name="password"></label>
  <div class="actions"><button type="submit">查看分享内容</button></div>
</form>
[% include "partials/footer.html.tpl" %]
