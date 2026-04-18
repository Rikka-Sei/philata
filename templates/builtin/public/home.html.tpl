[% include "partials/header.html.tpl" %]
<section>
  <h2>[[ page.heading ]]</h2>
  <p>[[ page.summary ]]</p>
[% if page.show_collections_link %]  <a href="/collections">查看收藏</a>
[% endif %]  <ul>
[% for item in collections %]    <li><a href="/collections/[[ item.slug ]]">[[ item.title ]]</a></li>
[% endfor %]  </ul>
</section>
[% include "partials/footer.html.tpl" %]
