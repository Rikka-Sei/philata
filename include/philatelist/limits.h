#ifndef PHILATELIST_LIMITS_H
#define PHILATELIST_LIMITS_H

#include <glib.h>

G_BEGIN_DECLS

typedef struct {
  gsize request_body_bytes;
  gsize upload_file_bytes;
  gsize form_field_bytes;
  guint multipart_file_count;
  guint comment_rate_capacity;   /* 每 IP 在窗口内允许的评论提交数（§4.8 反垃圾） */
  guint comment_rate_window_sec; /* 评论限流时间窗口，单位秒 */
} PhilatelistLimits;

#define PHILATELIST_DEFAULT_REQUEST_BODY_BYTES (8 * 1024 * 1024)
#define PHILATELIST_DEFAULT_UPLOAD_FILE_BYTES (4 * 1024 * 1024)
#define PHILATELIST_DEFAULT_FORM_FIELD_BYTES (64 * 1024)
#define PHILATELIST_DEFAULT_MULTIPART_FILE_COUNT 8
#define PHILATELIST_DEFAULT_COMMENT_RATE_CAPACITY 5
#define PHILATELIST_DEFAULT_COMMENT_RATE_WINDOW_SEC 60

G_END_DECLS

#endif
