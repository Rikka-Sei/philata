#ifndef PHILATA_I18N_H
#define PHILATA_I18N_H

#include <glib.h>

G_BEGIN_DECLS

#define PHILATA_I18N_ERROR philata_i18n_error_quark()

typedef enum {
  PHILATA_I18N_ERROR_LOAD /* 翻译目录无法加载 */
} PhilataI18nError;

typedef struct PhilataI18n PhilataI18n;

GQuark philata_i18n_error_quark(void);

/* 从 locale_dir 下的 <locale>.ini（GKeyFile 格式，[messages] 组）加载翻译目录。
 * UI 字符串外置于这些文件（§5.5）。default_locale 为查不到键时的回退语言。
 * 之所以用应用层目录而非 GNU gettext 运行时：MHD 多线程下需按请求/会话切换
 * 区域设置，而 gettext 的全局 setlocale 不适合 per-request 翻译。 */
PhilataI18n *philata_i18n_new(const gchar *locale_dir,
                                      const gchar *default_locale,
                                      GError **error);

void philata_i18n_free(PhilataI18n *i18n);

/* 在 locale 下翻译 key：该语言缺失时回退到 default_locale，仍缺失则原样返回 key。
 * 返回的字符串由 i18n 拥有，生命周期同 i18n。 */
const gchar *philata_i18n_translate(PhilataI18n *i18n,
                                        const gchar *locale,
                                        const gchar *key);

/* 依据 HTTP Accept-Language 头在可用语言中协商最佳 locale（按列出顺序取首个可用，
 * 仅比较主语言子标签，大小写不敏感）；无匹配则返回 default_locale。调用方负责 g_free。 */
gchar *philata_i18n_negotiate_locale(PhilataI18n *i18n,
                                         const gchar *accept_language);

G_END_DECLS

#endif /* PHILATA_I18N_H */
