[% include "partials/header.html.tpl" %]
<section>
  <h2>标签 [[ tag.category ]]: [[ tag.value ]]</h2>
  <ul>
[% for item in stamps %]    <li><a href="/stamps/[[ item.id ]]">[[ item.title ]]</a></li>
[% endfor %]  </ul>
</section>
[% include "partials/footer.html.tpl" %]
