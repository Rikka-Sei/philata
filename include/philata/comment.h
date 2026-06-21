#ifndef PHILATA_COMMENT_H
#define PHILATA_COMMENT_H

#include <glib.h>

#include "philata/config.h"

G_BEGIN_DECLS

#define PHILATA_COMMENT_ERROR philata_comment_error_quark()

typedef enum {
  PHILATA_COMMENT_ERROR_INVALID_AUTHOR,
  PHILATA_COMMENT_ERROR_INVALID_BODY,
  PHILATA_COMMENT_ERROR_STAMP_NOT_FOUND,
  PHILATA_COMMENT_ERROR_INVALID_STATUS
} PhilataCommentError;

typedef struct {
  gint64 id;
  gint64 stamp_id;
  gchar *author_name;
  gchar *author_email;
  gchar *body;
  gchar *status;
  gchar *created_at;
} PhilataComment;

GQuark philata_comment_error_quark(void);

void philata_comment_free(PhilataComment *comment);

/* Creates a comment in the 'pending' state (pre-moderation). The author name
 * and body are required; the e-mail is optional and never shown publicly. */
gboolean philata_comment_create(const PhilataConfig *config,
                                    gint64 stamp_id,
                                    const gchar *author_name,
                                    const gchar *author_email,
                                    const gchar *body,
                                    const gchar *author_ip,
                                    gint64 *comment_id,
                                    GError **error);

/* Approved comments for a stamp, oldest first — what the public portal shows. */
GPtrArray *philata_comment_list_approved(const PhilataConfig *config,
                                             gint64 stamp_id,
                                             GError **error);

/* Pending comments across all stamps, newest first — the moderation queue. */
GPtrArray *philata_comment_list_for_moderation(const PhilataConfig *config,
                                                   GError **error);

/* Moderation action: sets a comment's status to one of approved / spam /
 * deleted / pending. `updated` reports whether a matching comment existed. */
gboolean philata_comment_set_status(const PhilataConfig *config,
                                        gint64 comment_id,
                                        const gchar *status,
                                        gboolean *updated,
                                        GError **error);

G_END_DECLS

#endif
