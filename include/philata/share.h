#ifndef PHILATA_SHARE_H
#define PHILATA_SHARE_H

#include <glib.h>

#include "philata/config.h"

G_BEGIN_DECLS

#define PHILATA_SHARE_ERROR philata_share_error_quark()

typedef enum {
  PHILATA_SHARE_ERROR_INVALID_PASSWORD,
  PHILATA_SHARE_ERROR_INVALID_TOKEN,
  PHILATA_SHARE_ERROR_COLLECTION_NOT_FOUND,
  PHILATA_SHARE_ERROR_HASH_FAILED
} PhilataShareError;

GQuark philata_share_error_quark(void);

/* 分享链接的轻量视图，供管理后台列出某集合下的全部分享链接使用。 */
typedef struct {
  gchar *share_token;   /* 分享令牌（十六进制字符串） */
  gchar *expires_at;    /* 过期时间字符串；NULL 表示永不过期 */
  gboolean has_password; /* 是否设置了访问密码 */
} PhilataShareLink;

void philata_share_link_free(PhilataShareLink *link);

gboolean philata_share_create_collection_link(const PhilataConfig *config,
                                                  gint64 collection_id,
                                                  const gchar *password,
                                                  const gchar *expires_at,
                                                  gchar **share_token,
                                                  GError **error);

gboolean philata_share_lookup_collection_id(const PhilataConfig *config,
                                                const gchar *share_token,
                                                gint64 *collection_id,
                                                GError **error);

gboolean philata_share_authenticate_collection_link(const PhilataConfig *config,
                                                        const gchar *share_token,
                                                        const gchar *password,
                                                        gboolean *authenticated,
                                                        gint64 *collection_id,
                                                        GError **error);

gboolean philata_share_list_for_collection(const PhilataConfig *config,
                                               gint64 collection_id,
                                               GPtrArray **links,
                                               GError **error);

gboolean philata_share_revoke(const PhilataConfig *config,
                                  const gchar *share_token,
                                  GError **error);

G_END_DECLS

#endif
