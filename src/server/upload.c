#include "philata/http_server.h"

PhilataHttpUpload *
philata_http_upload_new(const gchar *filename,
                            const gchar *content_type,
                            const guint8 *data,
                            gsize data_len)
{
  PhilataHttpUpload *upload = g_new0(PhilataHttpUpload, 1);

  upload->filename = g_strdup(filename != NULL ? filename : "");
  upload->content_type = g_strdup(content_type != NULL ? content_type : "");
  upload->data = g_byte_array_new();
  if (data != NULL && data_len > 0) {
    g_byte_array_append(upload->data, data, data_len);
  }

  return upload;
}

void
philata_http_upload_free(PhilataHttpUpload *upload)
{
  if (upload == NULL) {
    return;
  }

  g_free(upload->filename);
  g_free(upload->content_type);
  if (upload->data != NULL) {
    g_byte_array_unref(upload->data);
  }
  g_free(upload);
}
