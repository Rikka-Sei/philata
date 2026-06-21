[% include "partials/header.html.tpl" %]
<p class="eyebrow">收藏</p>
<h1>[[ page.heading ]]</h1>
<ul class="grid">
[% for item in collections %]  <li class="card"><h3><a href="/collections/[[ item.slug ]]">[[ item.title ]]</a></h3><p>[[ item.description ]]</p><span class="meta">[[ item.slug ]]</span></li>
[% endfor %]</ul>
[% include "partials/footer.html.tpl" %]
