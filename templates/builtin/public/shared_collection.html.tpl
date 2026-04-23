[% include "partials/header.html.tpl" %]
<article>
  <h2>[[ collection.title ]]</h2>
[% if collection.description %]  <p>[[ collection.description ]]</p>
[% endif %]  <ul>
[% for item in stamps %]    <li>[[ item.title ]]</li>
[% endfor %]  </ul>
</article>
[% include "partials/footer.html.tpl" %]
