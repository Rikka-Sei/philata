[% include "partials/header.html.tpl" %]
<article>
  <h2>[[ collection.title ]]</h2>
  <p><strong>Slug:</strong> [[ collection.slug ]]</p>
[% if collection.description %]  <p>[[ collection.description ]]</p>
[% endif %]  <ul>
[% for item in stamps %]    <li><a href="/stamps/[[ item.id ]]">[[ item.title ]]</a></li>
[% endfor %]  </ul>
</article>
[% include "partials/footer.html.tpl" %]
