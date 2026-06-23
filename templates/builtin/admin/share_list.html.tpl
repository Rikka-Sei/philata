[% include "partials/header.html.tpl" %]
<p class="eyebrow">管理</p>
<h1>分享链接</h1>
<div class="actions"><a class="btn" href="/admin/collections/[[ page.slug ]]/shares/new">创建分享链接</a></div>
<ul class="stack-list">
[% for link in links %]  <li><span class="meta">[[ link.share_token ]]</span>[% if link.expires_at %] <span class="meta">· 过期 [[ link.expires_at ]]</span>[% endif %] <form action="/admin/collections/[[ page.slug ]]/shares/[[ link.share_token ]]/revoke" method="post" class="inline-form"><input type="hidden" name="csrf_token" value="[[ page.csrf_token ]]"><button type="submit" class="btn-ghost">撤销</button></form></li>
[% endfor %]</ul>
[% include "partials/footer.html.tpl" %]
