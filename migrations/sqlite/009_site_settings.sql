-- 站点设置（§3 可配置化）：键值表，供管理界面配置网站标题、图标等。
-- 引擎不再硬编码品牌名，标题/图标从此表读取（缺省值在此 seed）。
CREATE TABLE site_settings (
  setting_key TEXT PRIMARY KEY,
  setting_value TEXT NOT NULL DEFAULT ''
);
INSERT INTO site_settings (setting_key, setting_value) VALUES ('site_title', 'philata');
INSERT INTO site_settings (setting_key, setting_value) VALUES ('site_icon', '');
