#ifndef PHILATELIST_COMMENT_H
#define PHILATELIST_COMMENT_H

#include <glib.h>

#include "philatelist/config.h"

G_BEGIN_DECLS

#define PHILATELIST_COMMENT_ERROR philatelist_comment_error_quark()

typedef enum {
  PHILATELIST_COMMENT_ERROR_INVALID_AUTHOR,
  PHILATELIST_COMMENT_ERROR_INVALID_BODY,
  PHILATELIST_COMMENT_ERROR_STAMP_NOT_FOUND,
  PHILATELIST_COMMENT_ERROR_INVALID_STATUS
} PhilatelistCommentError;

typedef struct {
  gint64 id;
  gint64 stamp_id;
  gchar *author_name;
  gchar *author_email;
  gchar *body;
  gchar *status;
  gchar *created_at;
} PhilatelistComment;

GQuark philatelist_comment_error_quark(void);

void philatelist_comment_free(PhilatelistComment *comment);

/* Creates a comment in the 'pending' state (pre-moderation). The author name
 * and body are required; the e-mail is optional and never shown publicly. */
gboolean philatelist_comment_create(const PhilatelistConfig *config,
                                    gint64 stamp_id,
                                    const gchar *author_name,
                                    const gchar *author_email,
                                    const gchar *body,
                                    const gchar *author_ip,
                                    gint64 *comment_id,
                                    GError **error);

/* Approved comments for a stamp, oldest first — what the public portal shows. */
GPtrArray *philatelist_comment_list_approved(const PhilatelistConfig *config,
                                             gint64 stamp_id,
                                             GError **error);

/* Pending comments across all stamps, newest first — the moderation queue. */
GPtrArray *philatelist_comment_list_for_moderation(const PhilatelistConfig *config,
                                                   GError **error);

/* Moderation action: sets a comment's status to one of approved / spam /
 * deleted / pending. `updated` reports whether a matching comment existed. */
gboolean philatelist_comment_set_status(const PhilatelistConfig *config,
                                        gint64 comment_id,
                                        const gchar *status,
                                        gboolean *updated,
                                        GError **error);

G_END_DECLS

#endif
