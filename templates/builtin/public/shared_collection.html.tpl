[% include "partials/header.html.tpl" %]
<p class="eyebrow">分享收藏</p>
<h1>[[ collection.title ]]</h1>
[% if collection.description %]<p class="lede">[[ collection.description ]]</p>
[% endif %]<h2>邮票</h2>
<ul class="grid">
[% for item in stamps %]  <li class="card"><h3>[[ item.title ]]</h3><p>[[ item.description ]]</p></li>
[% endfor %]</ul>
[% include "partials/footer.html.tpl" %]
