[% include "partials/header.html.tpl" %]
<p class="eyebrow">[[ tag.category ]]</p>
<h1>[[ tag.value ]]</h1>
<h2>邮票</h2>
<ul class="stamp-grid">
[% for item in stamps %]  <li><figure class="stamp-figure"><a href="/stamps/[[ item.id ]]">[% if item.image_path %]<img src="/media/[[ item.image_path ]]" alt="[[ item.title ]]" loading="lazy">[% endif %]</a><figcaption><a href="/stamps/[[ item.id ]]">[[ item.title ]]</a></figcaption></figure></li>
[% endfor %]</ul>
[% include "partials/footer.html.tpl" %]
