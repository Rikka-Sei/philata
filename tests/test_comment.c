#include <glib.h>
#include <glib/gstdio.h>

#include "philatelist/collection.h"
#include "philatelist/comment.h"
#include "philatelist/migrate.h"
#include "philatelist/stamp.h"

static void
init_sqlite_config(PhilatelistConfig *config,
                   const gchar *db_path,
                   const gchar *migration_dir)
{
  memset(config, 0, sizeof(*config));
  config->db_backend = PHILATELIST_DB_BACKEND_SQLITE;
  config->sqlite_path = g_strdup(db_path);
  config->migration_dir = g_strdup(migration_dir);
  config->template_system_dirs = g_ptr_array_new_with_free_func(g_free);
}

static void
clear_inline_config(PhilatelistConfig *config)
{
  g_free(config->sqlite_path);
  g_free(config->migration_dir);
  if (config->template_system_dirs != NULL) {
    g_ptr_array_unref(config->template_system_dirs);
  }
}

static gchar *
project_migrations_dir(void)
{
  gchar *cwd = g_get_current_dir();
  gchar *dir = g_canonicalize_filename("../migrations", cwd);
  g_free(cwd);
  return dir;
}

static gint64
seed_collection_and_stamp(PhilatelistConfig *config)
{
  gint64 collection_id = 0;
  gint64 stamp_id = 0;
  GError *error = NULL;

  g_assert_true(philatelist_migrate_apply_pending(config, NULL, &error));
  g_assert_no_error(error);
  g_assert_true(philatelist_collection_create(config, "china-1897", "China 1897",
                                              "Public", TRUE, &collection_id, &error));
  g_assert_no_error(error);
  g_assert_true(philatelist_stamp_create(config, collection_id, "Red Revenue",
                                         "", "", &stamp_id, &error));
  g_assert_no_error(error);
  return stamp_id;
}

static void
test_comment_create_is_pending_and_hidden_until_approved(void)
{
  gchar *db_path = g_build_filename(g_get_tmp_dir(), "philatelist-comment-pending.db", NULL);
  gchar *migration_dir = project_migrations_dir();
  PhilatelistConfig config;
  gint64 stamp_id = 0;
  gint64 comment_id = 0;
  GPtrArray *approved = NULL;
  GPtrArray *moderation = NULL;
  GError *error = NULL;

  g_remove(db_path);
  init_sqlite_config(&config, db_path, migration_dir);
  stamp_id = seed_collection_and_stamp(&config);

  g_assert_true(philatelist_comment_create(&config, stamp_id, "Alice", "alice@example.com",
                                           "Lovely stamp!", "203.0.113.7", &comment_id, &error));
  g_assert_no_error(error);
  g_assert_cmpint(comment_id > 0, ==, 1);

  approved = philatelist_comment_list_approved(&config, stamp_id, &error);
  g_assert_no_error(error);
  g_assert_nonnull(approved);
  g_assert_cmpuint(approved->len, ==, 0);
  g_ptr_array_unref(approved);

  moderation = philatelist_comment_list_for_moderation(&config, &error);
  g_assert_no_error(error);
  g_assert_nonnull(moderation);
  g_assert_cmpuint(moderation->len, ==, 1);
  {
    PhilatelistComment *c = g_ptr_array_index(moderation, 0);
    g_assert_cmpstr(c->author_name, ==, "Alice");
    g_assert_cmpstr(c->status, ==, "pending");
    g_assert_cmpstr(c->body, ==, "Lovely stamp!");
  }
  g_ptr_array_unref(moderation);

  clear_inline_config(&config);
  g_assert_cmpint(g_remove(db_path), ==, 0);
  g_free(db_path);
  g_free(migration_dir);
}

static void
test_comment_rejects_empty_author_and_body(void)
{
  gchar *db_path = g_build_filename(g_get_tmp_dir(), "philatelist-comment-invalid.db", NULL);
  gchar *migration_dir = project_migrations_dir();
  PhilatelistConfig config;
  gint64 stamp_id = 0;
  gint64 comment_id = 0;
  GError *error = NULL;

  g_remove(db_path);
  init_sqlite_config(&config, db_path, migration_dir);
  stamp_id = seed_collection_and_stamp(&config);

  g_assert_false(philatelist_comment_create(&config, stamp_id, "   ", "", "Body",
                                            "ip", &comment_id, &error));
  g_assert_error(error, PHILATELIST_COMMENT_ERROR, PHILATELIST_COMMENT_ERROR_INVALID_AUTHOR);
  g_clear_error(&error);

  g_assert_false(philatelist_comment_create(&config, stamp_id, "Alice", "", "   ",
                                            "ip", &comment_id, &error));
  g_assert_error(error, PHILATELIST_COMMENT_ERROR, PHILATELIST_COMMENT_ERROR_INVALID_BODY);
  g_clear_error(&error);

  clear_inline_config(&config);
  g_assert_cmpint(g_remove(db_path), ==, 0);
  g_free(db_path);
  g_free(migration_dir);
}

static void
test_comment_moderation_transitions_visibility(void)
{
  gchar *db_path = g_build_filename(g_get_tmp_dir(), "philatelist-comment-moderate.db", NULL);
  gchar *migration_dir = project_migrations_dir();
  PhilatelistConfig config;
  gint64 stamp_id = 0;
  gint64 comment_id = 0;
  gboolean updated = FALSE;
  GPtrArray *approved = NULL;
  GError *error = NULL;

  g_remove(db_path);
  init_sqlite_config(&config, db_path, migration_dir);
  stamp_id = seed_collection_and_stamp(&config);

  g_assert_true(philatelist_comment_create(&config, stamp_id, "Bob", "", "Great find!",
                                           "198.51.100.4", &comment_id, &error));
  g_assert_no_error(error);

  approved = philatelist_comment_list_approved(&config, stamp_id, &error);
  g_assert_cmpuint(approved->len, ==, 0);
  g_ptr_array_unref(approved);

  g_assert_true(philatelist_comment_set_status(&config, comment_id, "approved", &updated, &error));
  g_assert_no_error(error);
  g_assert_true(updated);
  approved = philatelist_comment_list_approved(&config, stamp_id, &error);
  g_assert_cmpuint(approved->len, ==, 1);
  g_assert_cmpstr(((PhilatelistComment *) g_ptr_array_index(approved, 0))->author_name, ==, "Bob");
  g_ptr_array_unref(approved);

  g_assert_true(philatelist_comment_set_status(&config, comment_id, "spam", &updated, &error));
  g_assert_no_error(error);
  g_assert_true(updated);
  approved = philatelist_comment_list_approved(&config, stamp_id, &error);
  g_assert_cmpuint(approved->len, ==, 0);
  g_ptr_array_unref(approved);

  g_assert_false(philatelist_comment_set_status(&config, comment_id, "bogus", &updated, &error));
  g_assert_error(error, PHILATELIST_COMMENT_ERROR, PHILATELIST_COMMENT_ERROR_INVALID_STATUS);
  g_clear_error(&error);

  clear_inline_config(&config);
  g_assert_cmpint(g_remove(db_path), ==, 0);
  g_free(db_path);
  g_free(migration_dir);
}

int
main(int argc, char **argv)
{
  g_test_init(&argc, &argv, NULL);
  g_log_set_always_fatal(G_LOG_LEVEL_ERROR);

  g_test_add_func("/comment/create-is-pending-and-hidden-until-approved",
                  test_comment_create_is_pending_and_hidden_until_approved);
  g_test_add_func("/comment/rejects-empty-author-and-body",
                  test_comment_rejects_empty_author_and_body);
  g_test_add_func("/comment/moderation-transitions-visibility",
                  test_comment_moderation_transitions_visibility);

  return g_test_run();
}
