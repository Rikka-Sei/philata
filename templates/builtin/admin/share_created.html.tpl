[% include "partials/header.html.tpl" %]
<p class="eyebrow">管理</p>
<h1>分享链接已创建</h1>
<p class="lede">复制下面的地址，发送给需要查看的人。</p>
<div class="notice">[[ share.path ]]</div>
<dl class="facts">
  <div><dt>收藏</dt><dd>[[ collection.title ]]</dd></div>
  <div><dt>分享地址</dt><dd>[[ share.path ]]</dd></div>
</dl>
[% include "partials/footer.html.tpl" %]
