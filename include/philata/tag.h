#ifndef PHILATA_TAG_H
#define PHILATA_TAG_H

#include <glib.h>

#include "philata/config.h"
#include "philata/stamp.h"

G_BEGIN_DECLS

#define PHILATA_TAG_ERROR philata_tag_error_quark()

typedef enum {
  PHILATA_TAG_ERROR_INVALID_CATEGORY,
  PHILATA_TAG_ERROR_INVALID_VALUE,
  PHILATA_TAG_ERROR_STAMP_NOT_FOUND
} PhilataTagError;

typedef struct {
  gint64 id;
  gchar *category;
  gchar *value;
} PhilataTag;

GQuark philata_tag_error_quark(void);

void philata_tag_free(PhilataTag *tag);

gboolean philata_tag_attach_to_stamp(const PhilataConfig *config,
                                         gint64 stamp_id,
                                         const gchar *category,
                                         const gchar *value,
                                         gint64 *tag_id,
                                         GError **error);

gboolean philata_tag_detach_from_stamp(const PhilataConfig *config,
                                           gint64 stamp_id,
                                           const gchar *category,
                                           const gchar *value,
                                           GError **error);

GPtrArray *philata_tag_list_for_stamp(const PhilataConfig *config,
                                          gint64 stamp_id,
                                          GError **error);

GPtrArray *philata_tag_list_all(const PhilataConfig *config,
                                    GError **error);

gboolean philata_tag_find(const PhilataConfig *config,
                              const gchar *category,
                              const gchar *value,
                              PhilataTag **tag,
                              GError **error);

GPtrArray *philata_tag_list_public_stamps(const PhilataConfig *config,
                                              const gchar *category,
                                              const gchar *value,
                                              GError **error);

G_END_DECLS

#endif
