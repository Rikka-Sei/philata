[% include "partials/header.html.tpl" %]
<p class="eyebrow">邮票</p>
<h1>[[ stamp.title ]]</h1>
[% if stamp.image_path %]<figure class="stamp-figure"><img src="/media/[[ stamp.image_path ]]" alt="[[ stamp.title ]]" loading="lazy"></figure>
[% endif %][% if stamp.description %]<p class="lede">[[ stamp.description ]]</p>
[% endif %][% if stamp.has_exif %]<dl class="facts">
[% if stamp.exif_camera_make %]  <div><dt>相机</dt><dd>[[ stamp.exif_camera_make ]] [[ stamp.exif_camera_model ]]</dd></div>
[% endif %][% if stamp.exif_taken_at %]  <div><dt>拍摄时间</dt><dd>[[ stamp.exif_taken_at ]]</dd></div>
[% endif %]</dl>
[% endif %]
<p><a class="btn-ghost" href="/collections/[[ collection.slug ]]">[[ ui.nav_back_to_collection ]] [[ collection.title ]]</a></p>
<h2>[[ ui.comment_section ]]</h2>
<ul class="stack-list">
[% for comment in comments %]  <li><strong>[[ comment.author_name ]]</strong> [[ comment.body ]]</li>
[% endfor %]</ul>
<form class="stack" action="/stamps/[[ stamp.id ]]/comments" method="post">
  <label>昵称<input type="text" name="author_name" required></label>
  <label>邮箱（可选，不公开）<input type="email" name="author_email"></label>
  <label>评论<textarea name="body" required></textarea></label>
  <input type="text" name="website" autocomplete="off" tabindex="-1" aria-hidden="true" style="display:none">
  <div class="actions"><button type="submit">提交评论（经审核后显示）</button></div>
</form>
[% include "partials/footer.html.tpl" %]
