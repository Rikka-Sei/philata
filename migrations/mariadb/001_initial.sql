CREATE TABLE schema_migrations (
  version INT PRIMARY KEY,
  name VARCHAR(255) NOT NULL,
  applied_at TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP
);

CREATE TABLE admin_users (
  id BIGINT PRIMARY KEY AUTO_INCREMENT,
  username VARCHAR(255) NOT NULL UNIQUE,
  password_hash VARCHAR(255) NOT NULL,
  created_at TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP
);

CREATE TABLE collections (
  id BIGINT PRIMARY KEY AUTO_INCREMENT,
  slug VARCHAR(255) NOT NULL UNIQUE,
  title VARCHAR(255) NOT NULL,
  description TEXT NOT NULL,
  is_public TINYINT(1) NOT NULL DEFAULT 0,
  created_at TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP
);

CREATE TABLE stamps (
  id BIGINT PRIMARY KEY AUTO_INCREMENT,
  collection_id BIGINT NOT NULL,
  title VARCHAR(255) NOT NULL,
  description TEXT NOT NULL,
  image_path VARCHAR(1024) NOT NULL DEFAULT '',
  created_at TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP,
  CONSTRAINT fk_stamps_collection FOREIGN KEY (collection_id) REFERENCES collections(id)
);

CREATE TABLE tags (
  id BIGINT PRIMARY KEY AUTO_INCREMENT,
  category VARCHAR(128) NOT NULL,
  value VARCHAR(255) NOT NULL,
  UNIQUE KEY uq_tags_category_value (category, value)
);

CREATE TABLE stamp_tags (
  stamp_id BIGINT NOT NULL,
  tag_id BIGINT NOT NULL,
  PRIMARY KEY (stamp_id, tag_id),
  CONSTRAINT fk_stamp_tags_stamp FOREIGN KEY (stamp_id) REFERENCES stamps(id),
  CONSTRAINT fk_stamp_tags_tag FOREIGN KEY (tag_id) REFERENCES tags(id)
);
