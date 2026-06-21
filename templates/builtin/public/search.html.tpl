[% include "partials/header.html.tpl" %]
<p class="eyebrow">检索</p>
<h1>搜索结果</h1>
<p class="lede">[[ search.query ]]</p>
<form class="searchbar" action="/search" method="get" role="search">
  <input type="search" name="q" value="[[ search.query ]]" placeholder="搜索收藏、邮票或标签" aria-label="搜索">
  <button type="submit">搜索</button>
</form>
<h2>收藏</h2>
<ul class="grid">
[% for item in collections %]  <li class="card"><h3><a href="/collections/[[ item.slug ]]">[[ item.title ]]</a></h3><p>[[ item.description ]]</p><span class="meta">[[ item.slug ]]</span></li>
[% endfor %]</ul>
<h2>邮票</h2>
<ul class="stamp-grid">
[% for item in stamps %]  <li><figure class="stamp-figure">[% if item.image_path %]<a href="/stamps/[[ item.id ]]"><img src="/media/[[ item.image_path ]]" alt="[[ item.title ]]" loading="lazy"></a>[% endif %]<figcaption><a href="/stamps/[[ item.id ]]">[[ item.title ]]</a></figcaption></figure></li>
[% endfor %]</ul>
[% include "partials/footer.html.tpl" %]
