[% include "partials/header.html.tpl" %]
<p class="eyebrow">收藏馆</p>
<h1>[[ page.heading ]]</h1>
<p class="lede">[[ page.summary ]]</p>
<form class="searchbar" action="/search" method="get" role="search">
  <input type="search" name="q" placeholder="搜索收藏、邮票或标签" aria-label="搜索">
  <button type="submit">搜索</button>
</form>
<h2>公开收藏</h2>
<ul class="grid">
[% for item in collections %]  <li class="card"><h3><a href="/collections/[[ item.slug ]]">[[ item.title ]]</a></h3><p>[[ item.description ]]</p><span class="meta">[[ item.slug ]]</span></li>
[% endfor %]</ul>
<h2>标签云</h2>
<ul class="tags">
[% for tag in tags %]  <li><a class="tag" href="/tags/[[ tag.category ]]/[[ tag.value ]]">[[ tag.value ]]</a></li>
[% endfor %]</ul>
[% include "partials/footer.html.tpl" %]
