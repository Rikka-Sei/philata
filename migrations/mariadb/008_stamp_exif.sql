-- 邮票图像的 EXIF 元数据（§4.5）：上传时自动提取并存储，允许管理员手动覆盖。
-- GPS 字段默认不对公众展示（§0 决策），仅管理员可见。
ALTER TABLE stamps ADD COLUMN exif_taken_at TEXT NULL;
ALTER TABLE stamps ADD COLUMN exif_camera_make TEXT NULL;
ALTER TABLE stamps ADD COLUMN exif_camera_model TEXT NULL;
ALTER TABLE stamps ADD COLUMN exif_gps_latitude TEXT NULL;
ALTER TABLE stamps ADD COLUMN exif_gps_longitude TEXT NULL;
