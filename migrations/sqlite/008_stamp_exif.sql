-- 邮票图像的 EXIF 元数据（§4.5）：上传时自动提取并存储，允许管理员手动覆盖。
-- GPS 字段默认不对公众展示（§0 决策），仅管理员可见。
-- SQLite 每条 ALTER 只能新增一列，故逐列添加。
ALTER TABLE stamps ADD COLUMN exif_taken_at TEXT;
ALTER TABLE stamps ADD COLUMN exif_camera_make TEXT;
ALTER TABLE stamps ADD COLUMN exif_camera_model TEXT;
ALTER TABLE stamps ADD COLUMN exif_gps_latitude TEXT;
ALTER TABLE stamps ADD COLUMN exif_gps_longitude TEXT;
