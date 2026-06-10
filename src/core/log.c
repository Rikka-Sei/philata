#include <stdarg.h>
#include <stdio.h>
#include <syslog.h>

#include <glib/gstdio.h>

#include "log.h"

static PhilatelistLogLevel current_level = PHILATELIST_LOG_INFO;
static gboolean sink_stdout = TRUE;
static gboolean sink_file = FALSE;
static gboolean sink_syslog = FALSE;
static FILE *log_fp = NULL;

static const gchar *
level_label(PhilatelistLogLevel level)
{
  switch (level) {
    case PHILATELIST_LOG_ERROR: return "ERROR";
    case PHILATELIST_LOG_WARN:  return "WARN";
    case PHILATELIST_LOG_INFO:  return "INFO";
    case PHILATELIST_LOG_DEBUG: return "DEBUG";
  }
  return "UNKNOWN";
}

static int
syslog_priority(PhilatelistLogLevel level)
{
  switch (level) {
    case PHILATELIST_LOG_ERROR: return LOG_ERR;
    case PHILATELIST_LOG_WARN:  return LOG_WARNING;
    case PHILATELIST_LOG_INFO:  return LOG_INFO;
    case PHILATELIST_LOG_DEBUG: return LOG_DEBUG;
  }
  return LOG_INFO;
}

static int
syslog_facility_from_string(const gchar *facility)
{
  if (g_strcmp0(facility, "user") == 0) return LOG_USER;
  if (g_strcmp0(facility, "local0") == 0) return LOG_LOCAL0;
  if (g_strcmp0(facility, "local1") == 0) return LOG_LOCAL1;
  if (g_strcmp0(facility, "local2") == 0) return LOG_LOCAL2;
  if (g_strcmp0(facility, "local3") == 0) return LOG_LOCAL3;
  if (g_strcmp0(facility, "local4") == 0) return LOG_LOCAL4;
  if (g_strcmp0(facility, "local5") == 0) return LOG_LOCAL5;
  if (g_strcmp0(facility, "local6") == 0) return LOG_LOCAL6;
  if (g_strcmp0(facility, "local7") == 0) return LOG_LOCAL7;
  return LOG_DAEMON;
}

static void
log_message(PhilatelistLogLevel level, const gchar *format, va_list args)
{
  gchar *msg = NULL;
  gchar *line = NULL;

  if (level > current_level) return;

  msg = g_strdup_vprintf(format, args);
  line = g_strdup_printf("[%s] %s", level_label(level), msg);
  g_free(msg);

  if (sink_stdout) {
    g_print("%s\n", line);
  }
  if (sink_file && log_fp != NULL) {
    fprintf(log_fp, "%s\n", line);
    fflush(log_fp);
  }
  if (sink_syslog) {
    syslog(syslog_priority(level), "%s", line);
  }

  g_free(line);
}

void
philatelist_log_set_level(PhilatelistLogLevel level)
{
  current_level = level;
}

PhilatelistLogLevel
philatelist_log_level_from_string(const gchar *level)
{
  if (g_strcmp0(level, "error") == 0) return PHILATELIST_LOG_ERROR;
  if (g_strcmp0(level, "warn") == 0)  return PHILATELIST_LOG_WARN;
  if (g_strcmp0(level, "info") == 0)  return PHILATELIST_LOG_INFO;
  if (g_strcmp0(level, "debug") == 0) return PHILATELIST_LOG_DEBUG;
  return PHILATELIST_LOG_INFO;
}

void
philatelist_log_configure(PhilatelistLogLevel level,
                          gboolean to_stdout,
                          gboolean to_file,
                          gboolean to_syslog,
                          const gchar *file_path,
                          const gchar *syslog_facility)
{
  philatelist_log_shutdown();

  current_level = level;
  sink_stdout = to_stdout;
  sink_file = FALSE;
  sink_syslog = FALSE;

  if (to_file && file_path != NULL && file_path[0] != '\0') {
    log_fp = g_fopen(file_path, "a");
    if (log_fp != NULL) {
      sink_file = TRUE;
    } else {
      g_printerr("philatelist: unable to open log file '%s'; file logging disabled\n", file_path);
    }
  }

  if (to_syslog) {
    openlog("philatelist", LOG_PID | LOG_NDELAY, syslog_facility_from_string(syslog_facility));
    sink_syslog = TRUE;
  }

  /* Never leave the process completely silent. */
  if (!sink_stdout && !sink_file && !sink_syslog) {
    sink_stdout = TRUE;
  }
}

void
philatelist_log_shutdown(void)
{
  if (log_fp != NULL) {
    fclose(log_fp);
    log_fp = NULL;
  }
  if (sink_syslog) {
    closelog();
    sink_syslog = FALSE;
  }
  sink_file = FALSE;
}

void
philatelist_log_error(const gchar *format, ...)
{
  va_list args;
  va_start(args, format);
  log_message(PHILATELIST_LOG_ERROR, format, args);
  va_end(args);
}

void
philatelist_log_warn(const gchar *format, ...)
{
  va_list args;
  va_start(args, format);
  log_message(PHILATELIST_LOG_WARN, format, args);
  va_end(args);
}

void
philatelist_log_info(const gchar *format, ...)
{
  va_list args;
  va_start(args, format);
  log_message(PHILATELIST_LOG_INFO, format, args);
  va_end(args);
}

void
philatelist_log_debug(const gchar *format, ...)
{
  va_list args;
  va_start(args, format);
  log_message(PHILATELIST_LOG_DEBUG, format, args);
  va_end(args);
}
