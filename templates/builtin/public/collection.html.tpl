[% include "partials/header.html.tpl" %]
<article>
  <h2>[[ collection.title ]]</h2>
  <p><strong>Slug:</strong> [[ collection.slug ]]</p>
[% if collection.description %]  <p>[[ collection.description ]]</p>
[% endif %]</article>
[% include "partials/footer.html.tpl" %]
