[% include "partials/header.html.tpl" %]
<p class="eyebrow">索引</p>
<h1>标签</h1>
<ul class="tags">
[% for item in tags %]  <li><a class="tag" href="/tags/[[ item.category ]]/[[ item.value ]]">[[ item.category ]]: [[ item.value ]]</a></li>
[% endfor %]</ul>
[% include "partials/footer.html.tpl" %]
