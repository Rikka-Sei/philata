CREATE INDEX idx_collections_public ON collections(is_public);
CREATE INDEX idx_stamps_collection_id ON stamps(collection_id);
CREATE INDEX idx_tags_category_value ON tags(category, value);
