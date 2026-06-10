CREATE TABLE comments (
  id BIGINT PRIMARY KEY AUTO_INCREMENT,
  stamp_id BIGINT NOT NULL,
  author_name VARCHAR(255) NOT NULL,
  author_email VARCHAR(255) NOT NULL DEFAULT '',
  body TEXT NOT NULL,
  status VARCHAR(16) NOT NULL DEFAULT 'pending',
  author_ip VARCHAR(64) NOT NULL DEFAULT '',
  created_at TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP,
  CONSTRAINT fk_comments_stamp FOREIGN KEY (stamp_id) REFERENCES stamps(id)
);

CREATE INDEX idx_comments_stamp_status ON comments(stamp_id, status, id DESC);
CREATE INDEX idx_comments_status ON comments(status, id DESC);
