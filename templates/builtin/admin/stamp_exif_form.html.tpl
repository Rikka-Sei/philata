[% include "partials/header.html.tpl" %]
<section>
  <h2>编辑 [[ stamp.title ]] 的 EXIF</h2>
  <form action="/admin/stamps/[[ stamp.id ]]/exif" method="post">
    <input type="hidden" name="csrf_token" value="[[ page.csrf_token ]]">
    <label>拍摄时间<input type="text" name="exif_taken_at" value="[[ page.form.exif_taken_at ]]"></label>
    <label>相机制造商<input type="text" name="exif_camera_make" value="[[ page.form.exif_camera_make ]]"></label>
    <label>相机型号<input type="text" name="exif_camera_model" value="[[ page.form.exif_camera_model ]]"></label>
    <fieldset>
      <legend>GPS 坐标（仅管理员可见）</legend>
      <label>纬度<input type="text" name="exif_gps_latitude" value="[[ page.form.exif_gps_latitude ]]"></label>
      <label>经度<input type="text" name="exif_gps_longitude" value="[[ page.form.exif_gps_longitude ]]"></label>
    </fieldset>
    <button type="submit">保存 EXIF</button>
  </form>
</section>
[% include "partials/footer.html.tpl" %]
