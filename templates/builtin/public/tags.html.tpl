[% include "partials/header.html.tpl" %]
<section>
  <h2>标签</h2>
  <ul>
[% for item in tags %]    <li><a href="/tags/[[ item.category ]]/[[ item.value ]]">[[ item.category ]]: [[ item.value ]]</a></li>
[% endfor %]  </ul>
</section>
[% include "partials/footer.html.tpl" %]
