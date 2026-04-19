CREATE TABLE collection_revisions (
  id BIGINT PRIMARY KEY AUTO_INCREMENT,
  collection_id BIGINT NOT NULL,
  slug VARCHAR(255) NOT NULL,
  title VARCHAR(255) NOT NULL,
  description TEXT NOT NULL,
  is_public TINYINT(1) NOT NULL DEFAULT 0,
  revision_action VARCHAR(32) NOT NULL,
  recorded_at TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP
);

CREATE INDEX idx_collection_revisions_collection_id ON collection_revisions(collection_id, id DESC);
CREATE INDEX idx_collection_revisions_slug ON collection_revisions(slug, id DESC);
