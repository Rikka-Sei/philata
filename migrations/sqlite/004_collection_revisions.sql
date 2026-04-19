CREATE TABLE collection_revisions (
  id INTEGER PRIMARY KEY AUTOINCREMENT,
  collection_id INTEGER NOT NULL,
  slug TEXT NOT NULL,
  title TEXT NOT NULL,
  description TEXT NOT NULL DEFAULT '',
  is_public INTEGER NOT NULL DEFAULT 0,
  revision_action TEXT NOT NULL,
  recorded_at TEXT NOT NULL DEFAULT CURRENT_TIMESTAMP
);

CREATE INDEX idx_collection_revisions_collection_id ON collection_revisions(collection_id, id DESC);
CREATE INDEX idx_collection_revisions_slug ON collection_revisions(slug, id DESC);
