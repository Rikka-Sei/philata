[% include "partials/header.html.tpl" %]
<section>
  <h2>[[ page.heading ]]</h2>
  <p>[[ page.summary ]]</p>
  <form action="/search" method="get" role="search">
    <input type="search" name="q" placeholder="搜索收藏、邮票或标签">
    <button type="submit">搜索</button>
  </form>
[% if page.show_collections_link %]  <a href="/collections">查看收藏</a>
[% endif %]  <ul>
[% for item in collections %]    <li><a href="/collections/[[ item.slug ]]">[[ item.title ]]</a></li>
[% endfor %]  </ul>
  <nav aria-label="标签云">
[% for tag in tags %]    <a href="/tags/[[ tag.category ]]/[[ tag.value ]]">[[ tag.value ]]</a>
[% endfor %]  </nav>
</section>
[% include "partials/footer.html.tpl" %]
