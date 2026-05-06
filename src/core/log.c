#include "log.h"

static PhilatelistLogLevel current_level = PHILATELIST_LOG_INFO;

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

static void
log_message(PhilatelistLogLevel level, const gchar *format, va_list args)
{
  gchar *msg = NULL;
  gchar *line = NULL;

  if (level > current_level) return;

  msg = g_strdup_vprintf(format, args);
  line = g_strdup_printf("[%s] %s", level_label(level), msg);
  g_free(msg);

  g_print("%s\n", line);
  g_free(line);
}

void
philatelist_log_set_level(PhilatelistLogLevel level)
{
  current_level = level;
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
