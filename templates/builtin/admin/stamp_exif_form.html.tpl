[% include "partials/header.html.tpl" %]
<p class="eyebrow">管理</p>
<h1>编辑 [[ stamp.title ]] 的 EXIF</h1>
<form class="stack" action="/admin/stamps/[[ stamp.id ]]/exif" method="post">
  <input type="hidden" name="csrf_token" value="[[ page.csrf_token ]]">
  <label>拍摄时间<input type="text" name="exif_taken_at" value="[[ page.form.exif_taken_at ]]"></label>
  <label>相机制造商<input type="text" name="exif_camera_make" value="[[ page.form.exif_camera_make ]]"></label>
  <label>相机型号<input type="text" name="exif_camera_model" value="[[ page.form.exif_camera_model ]]"></label>
  <h3>GPS 坐标</h3>
  <p class="meta">仅管理员可见</p>
  <label>纬度<input type="text" name="exif_gps_latitude" value="[[ page.form.exif_gps_latitude ]]"></label>
  <label>经度<input type="text" name="exif_gps_longitude" value="[[ page.form.exif_gps_longitude ]]"></label>
  <button type="submit">保存 EXIF</button>
</form>
[% include "partials/footer.html.tpl" %]
