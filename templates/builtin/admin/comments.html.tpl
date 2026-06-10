[% include "partials/header.html.tpl" %]
<section>
  <h2>评论审核</h2>
  <ul>
[% for comment in comments %]    <li>
      <p><strong>[[ comment.author_name ]]</strong>：[[ comment.body ]]</p>
      <form action="/admin/comments/[[ comment.id ]]/moderate" method="post">
        <input type="hidden" name="csrf_token" value="[[ page.csrf_token ]]">
        <button type="submit" name="action" value="approve">通过</button>
        <button type="submit" name="action" value="spam">标记垃圾</button>
        <button type="submit" name="action" value="delete">删除</button>
      </form>
    </li>
[% endfor %]  </ul>
</section>
[% include "partials/footer.html.tpl" %]
