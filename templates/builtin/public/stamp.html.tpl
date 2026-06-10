[% include "partials/header.html.tpl" %]
<article>
  <h2>[[ stamp.title ]]</h2>
[% if stamp.description %]  <p>[[ stamp.description ]]</p>
[% endif %][% if stamp.image_path %]  <img src="/media/[[ stamp.image_path ]]" alt="[[ stamp.title ]]" loading="lazy">
[% endif %][% if stamp.exif_camera_make %]  <p class="exif-camera">相机：[[ stamp.exif_camera_make ]] [[ stamp.exif_camera_model ]]</p>
[% endif %][% if stamp.exif_taken_at %]  <p class="exif-taken">拍摄时间：[[ stamp.exif_taken_at ]]</p>
[% endif %]  <p><a href="/collections/[[ collection.slug ]]">[[ ui.nav_back_to_collection ]] [[ collection.title ]]</a></p>
</article>
<section aria-label="评论">
  <h3>[[ ui.comment_section ]]</h3>
  <ul>
[% for comment in comments %]    <li><strong>[[ comment.author_name ]]</strong>：[[ comment.body ]]</li>
[% endfor %]  </ul>
  <form action="/stamps/[[ stamp.id ]]/comments" method="post">
    <label>昵称<input type="text" name="author_name" required></label>
    <label>邮箱（可选，不公开）<input type="email" name="author_email"></label>
    <label>评论<textarea name="body" required></textarea></label>
    <input type="text" name="website" autocomplete="off" tabindex="-1" aria-hidden="true" style="display:none">
    <button type="submit">提交评论（经审核后显示）</button>
  </form>
</section>
[% include "partials/footer.html.tpl" %]
