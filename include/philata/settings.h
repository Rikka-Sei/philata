#ifndef PHILATA_SETTINGS_H
#define PHILATA_SETTINGS_H

#include <glib.h>

#include "philata/config.h"

G_BEGIN_DECLS

/* 读取站点设置。找到时 *value 为新分配字符串；未找到时 *value=NULL。
 * 仅在 IO/SQL 错误时返回 FALSE，键不存在不算错误。 */
gboolean philata_settings_get(const PhilataConfig *config,
                              const gchar *key,
                              gchar **value,
                              GError **error);

/* 写入站点设置（upsert：先删后插，跨后端通用）。 */
gboolean philata_settings_set(const PhilataConfig *config,
                              const gchar *key,
                              const gchar *value,
                              GError **error);

G_END_DECLS

#endif
