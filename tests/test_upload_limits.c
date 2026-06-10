#include <arpa/inet.h>
#include <glib.h>
#include <glib/gstdio.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <netinet/in.h>
#include <unistd.h>

#include <stdio.h>

#include "philatelist/http_server.h"
#include "philatelist/limits.h"

#include <errno.h>
#include <string.h>

typedef struct {
  const gchar *name;
  const gchar *filename;
  const gchar *content_type;
  gsize size;
  gchar fill;
} MultipartPart;

static guint
find_ephemeral_port(void)
{
  gint sock = -1;
  struct sockaddr_in address = { 0 };
  socklen_t address_len = sizeof(address);
  guint port = 0;
  guint candidate = 0;

  for (candidate = 18080; candidate <= 18120; candidate++) {
    sock = socket(AF_INET, SOCK_STREAM, 0);
    if (sock < 0) {
      return 0;
    }

    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    address.sin_port = htons((guint16) candidate);

    if (bind(sock, (struct sockaddr *) &address, sizeof(address)) == 0 &&
        getsockname(sock, (struct sockaddr *) &address, &address_len) == 0) {
      port = ntohs(address.sin_port);
      close(sock);
      return port;
    }

    close(sock);
  }

  return port;
}

static void
init_limit_http_config(PhilatelistConfig *config,
                       guint port,
                       gsize request_body_limit,
                       gsize upload_file_limit,
                       gsize form_field_limit,
                       guint file_count_limit)
{
  memset(config, 0, sizeof(*config));
  config->http_listen = g_strdup("127.0.0.1");
  config->http_port = port;
  config->limits.request_body_bytes = request_body_limit;
  config->limits.upload_file_bytes = upload_file_limit;
  config->limits.form_field_bytes = form_field_limit;
  config->limits.multipart_file_count = file_count_limit;
}

static void
clear_limit_http_config(PhilatelistConfig *config)
{
  g_free(config->http_listen);
}

static gboolean
write_all(int fd, const gchar *data, gsize len)
{
  gsize offset = 0;

  while (offset < len) {
    ssize_t written = send(fd, data + offset, len - offset, 0);
    if (written < 0) {
      if (errno == EINTR) {
        continue;
      }
      return FALSE;
    }

    offset += (gsize) written;
  }

  return TRUE;
}

static gchar *
build_multipart_body(const gchar *boundary,
                     const MultipartPart *parts,
                     gsize part_count)
{
  GString *body = g_string_new(NULL);

  for (gsize i = 0; i < part_count; i++) {
    const MultipartPart *part = &parts[i];

    g_string_append_printf(body, "--%s\r\n", boundary);
    if (part->filename != NULL && part->filename[0] != '\0') {
      g_string_append_printf(body,
                             "Content-Disposition: form-data; name=\"%s\"; filename=\"%s\"\r\n"
                             "Content-Type: %s\r\n\r\n",
                             part->name,
                             part->filename,
                             part->content_type != NULL ? part->content_type : "application/octet-stream");
    } else {
      g_string_append_printf(body,
                             "Content-Disposition: form-data; name=\"%s\"\r\n\r\n",
                             part->name);
    }

    for (gsize j = 0; j < part->size; j++) {
      g_string_append_c(body, part->fill);
    }
    g_string_append(body, "\r\n");
  }

  g_string_append_printf(body, "--%s--\r\n", boundary);
  return g_string_free(body, FALSE);
}

static guint
send_http_request(guint port,
                  const gchar *method,
                  const gchar *path,
                  const gchar *content_type,
                  const gchar *body,
                  gsize body_len)
{
  int sock = -1;
  struct sockaddr_in address = { 0 };
  GString *request = g_string_new(NULL);
  GByteArray *response = g_byte_array_new();
  gchar read_buffer[1024] = { 0 };
  ssize_t read_count = 0;
  guint status = 0;

  sock = socket(AF_INET, SOCK_STREAM, 0);
  g_assert_cmpint(sock, >=, 0);

  address.sin_family = AF_INET;
  address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  address.sin_port = htons((guint16) port);

  g_assert_cmpint(connect(sock,
                         (struct sockaddr *) &address,
                         (socklen_t) sizeof(address)),
                  ==,
                  0);

  g_string_append_printf(request,
                        "%s %s HTTP/1.1\r\n"
                        "Host: 127.0.0.1:%u\r\n"
                        "Connection: close\r\n"
                        "Content-Type: %s\r\n"
                        "Content-Length: %zu\r\n"
                        "\r\n",
                        method,
                        path,
                        port,
                        content_type,
                        body_len);

  g_string_append_len(request, body, (gssize) body_len);
  g_assert_true(write_all(sock, request->str, request->len));

  while ((read_count = recv(sock, read_buffer, sizeof(read_buffer), 0)) > 0) {
    g_byte_array_append(response, (const guint8 *) read_buffer, (gsize) read_count);
  }

  close(sock);
  g_string_free(request, TRUE);

  if (response->len > 0) {
    gchar *status_start = g_new0(gchar, response->len + 1);
    memcpy(status_start, response->data, response->len);
    status_start[response->len] = '\0';
    sscanf(status_start, "HTTP/%*s %u", &status);
    g_free(status_start);
  }

  g_byte_array_unref(response);

  return status;
}

static gboolean
init_multipart_request_server(PhilatelistHttpServer **server_out,
                             PhilatelistConfig *config,
                             gsize request_body_limit,
                             gsize upload_file_limit,
                             gsize form_field_limit,
                             guint file_count_limit)
{
  guint port = find_ephemeral_port();
  GError *error = NULL;

  if (port == 0) {
    g_test_skip("unable to allocate ephemeral loopback port in current environment");
    *server_out = NULL;
    return FALSE;
  }

  init_limit_http_config(config, port, request_body_limit, upload_file_limit, form_field_limit, file_count_limit);

  *server_out = philatelist_http_server_start(config, &error);
  g_assert_nonnull(*server_out);
  g_assert_no_error(error);
  return TRUE;
}

static void
test_request_body_limit_on_admin_post_without_session(void)
{
  PhilatelistConfig config = { 0 };
  PhilatelistHttpServer *server = NULL;
  gchar *body = g_strnfill(64, 'a');
  gchar *content_type = g_strdup("text/plain");
  guint status = 0;

  if (!init_multipart_request_server(&server,
                                    &config,
                                    32,
                                    1024,
                                    1024,
                                    4)) {
    return;
  }
  status = send_http_request(config.http_port,
                            "POST",
                            "/admin/collections",
                            content_type,
                            body,
                            64);
  g_assert_cmpuint(status, ==, 413);

  philatelist_http_server_stop(server);
  clear_limit_http_config(&config);
  g_free(body);
  g_free(content_type);
}

static void
test_request_body_limit_boundary_is_allowed_for_admin_post_without_session(void)
{
  PhilatelistConfig config = { 0 };
  PhilatelistHttpServer *server = NULL;
  gchar *body = g_strnfill(32, 'a');
  gchar *content_type = g_strdup("text/plain");
  guint status = 0;

  if (!init_multipart_request_server(&server,
                                    &config,
                                    32,
                                    1024,
                                    1024,
                                    4)) {
    return;
  }
  status = send_http_request(config.http_port,
                            "POST",
                            "/admin/collections",
                            content_type,
                            body,
                            32);
  g_assert_cmpuint(status, !=, 413);

  philatelist_http_server_stop(server);
  clear_limit_http_config(&config);
  g_free(body);
  g_free(content_type);
}

static void
test_form_field_limit_is_enforced(void)
{
  PhilatelistConfig config = { 0 };
  PhilatelistHttpServer *server = NULL;
  gchar *body = NULL;
  guint status = 0;
  MultipartPart parts[] = {
    { "username", NULL, "text/plain", 32, 'u' },
    { "password", NULL, "text/plain", 2, 'p' },
  };
  const gchar *boundary = "test-boundary";

  if (!init_multipart_request_server(&server,
                                    &config,
                                    1024,
                                    PHILATELIST_DEFAULT_UPLOAD_FILE_BYTES,
                                    8,
                                    PHILATELIST_DEFAULT_MULTIPART_FILE_COUNT)) {
    return;
  }

  body = build_multipart_body(boundary, parts, G_N_ELEMENTS(parts));
  gchar *content_type = g_strdup_printf("multipart/form-data; boundary=%s", boundary);
  status = send_http_request(config.http_port,
                            "POST",
                            "/admin/login",
                            content_type,
                            body,
                            strlen(body));
  g_assert_cmpuint(status, ==, 413);

  philatelist_http_server_stop(server);
  clear_limit_http_config(&config);
  g_free(body);
  g_free(content_type);
}

static void
test_upload_file_limit_is_enforced(void)
{
  PhilatelistConfig config = { 0 };
  PhilatelistHttpServer *server = NULL;
  gchar *body = NULL;
  gchar *content_type = NULL;
  guint status = 0;
  MultipartPart parts[] = {
    { "image", "photo.bin", "image/png", 16, 'I' },
  };
  const gchar *boundary = "test-boundary-2";

  if (!init_multipart_request_server(&server,
                                    &config,
                                    PHILATELIST_DEFAULT_REQUEST_BODY_BYTES,
                                    8,
                                    PHILATELIST_DEFAULT_FORM_FIELD_BYTES,
                                    PHILATELIST_DEFAULT_MULTIPART_FILE_COUNT)) {
    return;
  }

  body = build_multipart_body(boundary, parts, G_N_ELEMENTS(parts));
  content_type = g_strdup_printf("multipart/form-data; boundary=%s", boundary);
  status = send_http_request(config.http_port,
                            "POST",
                            "/admin/login",
                            content_type,
                            body,
                            strlen(body));
  g_assert_cmpuint(status, ==, 413);

  philatelist_http_server_stop(server);
  clear_limit_http_config(&config);
  g_free(body);
  g_free(content_type);
}

static void
test_multipart_file_count_is_enforced(void)
{
  PhilatelistConfig config = { 0 };
  PhilatelistHttpServer *server = NULL;
  gchar *body = NULL;
  gchar *content_type = NULL;
  guint status = 0;
  MultipartPart parts[] = {
    { "image1", "a.bin", "image/png", 1, 'A' },
    { "image2", "b.bin", "image/png", 1, 'B' },
  };
  const gchar *boundary = "test-boundary-3";

  if (!init_multipart_request_server(&server,
                                    &config,
                                    PHILATELIST_DEFAULT_REQUEST_BODY_BYTES,
                                    PHILATELIST_DEFAULT_UPLOAD_FILE_BYTES,
                                    PHILATELIST_DEFAULT_FORM_FIELD_BYTES,
                                    1)) {
    return;
  }

  body = build_multipart_body(boundary, parts, G_N_ELEMENTS(parts));
  content_type = g_strdup_printf("multipart/form-data; boundary=%s", boundary);
  status = send_http_request(config.http_port,
                            "POST",
                            "/admin/login",
                            content_type,
                            body,
                            strlen(body));
  g_assert_cmpuint(status, ==, 413);

  philatelist_http_server_stop(server);
  clear_limit_http_config(&config);
  g_free(body);
  g_free(content_type);
}

int
main(int argc, char **argv)
{
  g_test_init(&argc, &argv, NULL);

  g_test_add_func("/upload-limits/request-body/over-limit", test_request_body_limit_on_admin_post_without_session);
  g_test_add_func("/upload-limits/request-body/boundary", test_request_body_limit_boundary_is_allowed_for_admin_post_without_session);
  g_test_add_func("/upload-limits/form-field/over-limit", test_form_field_limit_is_enforced);
  g_test_add_func("/upload-limits/file/over-limit", test_upload_file_limit_is_enforced);
  g_test_add_func("/upload-limits/file-count/over-limit", test_multipart_file_count_is_enforced);

  return g_test_run();
}
