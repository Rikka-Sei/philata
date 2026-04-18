[% include "partials/header.html.tpl" %]
<section>
  <h2>[[ page.heading ]]</h2>
  <ul>
[% for item in collections %]    <li>[[ item.title ]]</li>
[% endfor %]  </ul>
</section>
[% include "partials/footer.html.tpl" %]
