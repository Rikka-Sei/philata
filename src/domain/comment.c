#include "philata/comment.h"

#include "philata/input.h"
#include "philata/orm.h"
#include "philata/stamp.h"
#include "comment_repo.h"

GQuark
philata_comment_error_quark(void)
{
  return g_quark_from_static_string("philata-comment-error");
}

void
philata_comment_free(PhilataComment *comment)
{
  if (comment == NULL) {
    return;
  }

  g_free(comment->author_name);
  g_free(comment->author_email);
  g_free(comment->body);
  g_free(comment->status);
  g_free(comment->created_at);
  g_free(comment);
}

gboolean
philata_comment_create(const PhilataConfig *config,
                           gint64 stamp_id,
                           const gchar *author_name,
                           const gchar *author_email,
                           const gchar *body,
                           const gchar *author_ip,
                           gint64 *comment_id,
                           GError **error)
{
  gchar *normalized_author = NULL;
  gchar *normalized_body = NULL;
  PhilataStamp *stamp = NULL;
  PhilataOrm *orm = NULL;
  GError *local_error = NULL;
  gboolean ok = FALSE;

  if (comment_id != NULL) {
    *comment_id = 0;
  }

  if (!philata_input_normalize(author_name, 255, &normalized_author, &local_error)) {
    g_set_error(error,
                PHILATA_COMMENT_ERROR,
                PHILATA_COMMENT_ERROR_INVALID_AUTHOR,
                "%s",
                local_error != NULL ? local_error->message : "author name is required");
    g_clear_error(&local_error);
    g_free(normalized_author);
    return FALSE;
  }

  if (!philata_input_normalize(body, 4096, &normalized_body, &local_error)) {
    g_set_error(error,
                PHILATA_COMMENT_ERROR,
                PHILATA_COMMENT_ERROR_INVALID_BODY,
                "%s",
                local_error != NULL ? local_error->message : "comment body is required");
    g_clear_error(&local_error);
    g_free(normalized_author);
    g_free(normalized_body);
    return FALSE;
  }

  if (!philata_stamp_get_by_id(config, stamp_id, &stamp, error) || stamp == NULL) {
    g_clear_error(error);
    g_set_error(error,
                PHILATA_COMMENT_ERROR,
                PHILATA_COMMENT_ERROR_STAMP_NOT_FOUND,
                "stamp does not exist");
    g_free(normalized_author);
    g_free(normalized_body);
    return FALSE;
  }
  philata_stamp_free(stamp);

  orm = philata_orm_open(config, error);
  if (orm == NULL) {
    g_free(normalized_author);
    g_free(normalized_body);
    return FALSE;
  }

  ok = philata_comment_repo_create(orm,
                                       stamp_id,
                                       normalized_author,
                                       author_email != NULL ? author_email : "",
                                       normalized_body,
                                       author_ip,
                                       comment_id,
                                       error);
  philata_orm_close(orm);
  g_free(normalized_author);
  g_free(normalized_body);
  return ok;
}

GPtrArray *
philata_comment_list_approved(const PhilataConfig *config,
                                  gint64 stamp_id,
                                  GError **error)
{
  PhilataOrm *orm = philata_orm_open(config, error);
  GPtrArray *results = NULL;

  if (orm == NULL) {
    return NULL;
  }

  results = philata_comment_repo_list_by_stamp_status(orm, stamp_id, "approved", error);
  philata_orm_close(orm);
  return results;
}

GPtrArray *
philata_comment_list_for_moderation(const PhilataConfig *config,
                                        GError **error)
{
  PhilataOrm *orm = philata_orm_open(config, error);
  GPtrArray *results = NULL;

  if (orm == NULL) {
    return NULL;
  }

  results = philata_comment_repo_list_by_status(orm, "pending", error);
  philata_orm_close(orm);
  return results;
}

gboolean
philata_comment_set_status(const PhilataConfig *config,
                               gint64 comment_id,
                               const gchar *status,
                               gboolean *updated,
                               GError **error)
{
  PhilataOrm *orm = NULL;
  gboolean ok = FALSE;

  if (updated != NULL) {
    *updated = FALSE;
  }

  if (g_strcmp0(status, "approved") != 0 &&
      g_strcmp0(status, "spam") != 0 &&
      g_strcmp0(status, "deleted") != 0 &&
      g_strcmp0(status, "pending") != 0) {
    g_set_error(error,
                PHILATA_COMMENT_ERROR,
                PHILATA_COMMENT_ERROR_INVALID_STATUS,
                "invalid comment status: %s",
                status != NULL ? status : "(null)");
    return FALSE;
  }

  orm = philata_orm_open(config, error);
  if (orm == NULL) {
    return FALSE;
  }

  ok = philata_comment_repo_update_status(orm, comment_id, status, updated, error);
  philata_orm_close(orm);
  return ok;
}
