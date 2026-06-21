#ifndef PHILATA_LOG_H
#define PHILATA_LOG_H

#include <glib.h>

G_BEGIN_DECLS

typedef enum {
  PHILATA_LOG_ERROR,
  PHILATA_LOG_WARN,
  PHILATA_LOG_INFO,
  PHILATA_LOG_DEBUG
} PhilataLogLevel;

void philata_log_set_level(PhilataLogLevel level);

PhilataLogLevel philata_log_level_from_string(const gchar *level);

void philata_log_configure(PhilataLogLevel level,
                               gboolean to_stdout,
                               gboolean to_file,
                               gboolean to_syslog,
                               const gchar *file_path,
                               const gchar *syslog_facility);

void philata_log_shutdown(void);

void philata_log_error(const gchar *format, ...) G_GNUC_PRINTF(1, 2);
void philata_log_warn(const gchar *format, ...) G_GNUC_PRINTF(1, 2);
void philata_log_info(const gchar *format, ...) G_GNUC_PRINTF(1, 2);
void philata_log_debug(const gchar *format, ...) G_GNUC_PRINTF(1, 2);

G_END_DECLS

#endif
