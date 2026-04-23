CREATE TABLE collection_share_links (
  id BIGINT PRIMARY KEY AUTO_INCREMENT,
  collection_id BIGINT NOT NULL,
  share_token VARCHAR(64) NOT NULL UNIQUE,
  password_hash VARCHAR(255) NOT NULL,
  created_at TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP,
  CONSTRAINT fk_collection_share_links_collection FOREIGN KEY (collection_id) REFERENCES collections(id)
);

CREATE INDEX idx_collection_share_links_collection_id ON collection_share_links(collection_id);
