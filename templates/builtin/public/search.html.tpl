[% include "partials/header.html.tpl" %]
<section>
  <h2>搜索结果：[[ search.query ]]</h2>
  <h3>收藏</h3>
  <ul>
[% for item in collections %]    <li><a href="/collections/[[ item.slug ]]">[[ item.title ]]</a></li>
[% endfor %]  </ul>
  <h3>邮票</h3>
  <ul>
[% for item in stamps %]    <li><a href="/stamps/[[ item.id ]]">[[ item.title ]]</a></li>
[% endfor %]  </ul>
</section>
[% include "partials/footer.html.tpl" %]
