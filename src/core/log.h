#ifndef PHILATELIST_LOG_H
#define PHILATELIST_LOG_H

#include <glib.h>

G_BEGIN_DECLS

typedef enum {
  PHILATELIST_LOG_ERROR,
  PHILATELIST_LOG_WARN,
  PHILATELIST_LOG_INFO,
  PHILATELIST_LOG_DEBUG
} PhilatelistLogLevel;

void philatelist_log_set_level(PhilatelistLogLevel level);

PhilatelistLogLevel philatelist_log_level_from_string(const gchar *level);

void philatelist_log_configure(PhilatelistLogLevel level,
                               gboolean to_stdout,
                               gboolean to_file,
                               gboolean to_syslog,
                               const gchar *file_path,
                               const gchar *syslog_facility);

void philatelist_log_shutdown(void);

void philatelist_log_error(const gchar *format, ...) G_GNUC_PRINTF(1, 2);
void philatelist_log_warn(const gchar *format, ...) G_GNUC_PRINTF(1, 2);
void philatelist_log_info(const gchar *format, ...) G_GNUC_PRINTF(1, 2);
void philatelist_log_debug(const gchar *format, ...) G_GNUC_PRINTF(1, 2);

G_END_DECLS

#endif
