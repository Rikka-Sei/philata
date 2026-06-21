[% include "partials/header.html.tpl" %]
<p class="eyebrow">管理</p>
<h1>评论审核</h1>
<p class="lede">审核访客提交的待处理评论。</p>
<h2>待审队列</h2>
[% if comments %]<ul class="stack-list">
[% for comment in comments %]  <li>
    <p>[[ comment.body ]]</p>
    <p class="meta">[[ comment.author_name ]] · [[ comment.created_at ]]</p>
    <form action="/admin/comments/[[ comment.id ]]/moderate" method="post"><input type="hidden" name="csrf_token" value="[[ page.csrf_token ]]"><div class="actions"><button type="submit" name="action" value="approve">通过</button><button class="btn-ghost" type="submit" name="action" value="spam">标记垃圾</button><button class="btn-ghost" type="submit" name="action" value="delete">删除</button></div></form>
  </li>
[% endfor %]</ul>
[% endif %][% include "partials/footer.html.tpl" %]
