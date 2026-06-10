CREATE TABLE comments (
  id INTEGER PRIMARY KEY AUTOINCREMENT,
  stamp_id INTEGER NOT NULL,
  author_name TEXT NOT NULL,
  author_email TEXT NOT NULL DEFAULT '',
  body TEXT NOT NULL,
  status TEXT NOT NULL DEFAULT 'pending',
  author_ip TEXT NOT NULL DEFAULT '',
  created_at TEXT NOT NULL DEFAULT CURRENT_TIMESTAMP,
  FOREIGN KEY (stamp_id) REFERENCES stamps(id)
);

CREATE INDEX idx_comments_stamp_status ON comments(stamp_id, status, id DESC);
CREATE INDEX idx_comments_status ON comments(status, id DESC);
