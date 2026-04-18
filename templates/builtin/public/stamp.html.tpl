[% include "partials/header.html.tpl" %]
<article>
  <h2>[[ stamp.title ]]</h2>
[% if stamp.description %]  <p>[[ stamp.description ]]</p>
[% endif %][% if stamp.image_path %]  <p><strong>图片路径:</strong> [[ stamp.image_path ]]</p>
[% endif %]  <p><a href="/collections/[[ collection.slug ]]">返回收藏 [[ collection.title ]]</a></p>
</article>
[% include "partials/footer.html.tpl" %]
