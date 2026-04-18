#ifndef PHILATELIST_TAG_H
#define PHILATELIST_TAG_H

#include <glib.h>

#include "philatelist/config.h"
#include "philatelist/stamp.h"

G_BEGIN_DECLS

#define PHILATELIST_TAG_ERROR philatelist_tag_error_quark()

typedef enum {
  PHILATELIST_TAG_ERROR_INVALID_CATEGORY,
  PHILATELIST_TAG_ERROR_INVALID_VALUE,
  PHILATELIST_TAG_ERROR_STAMP_NOT_FOUND
} PhilatelistTagError;

typedef struct {
  gint64 id;
  gchar *category;
  gchar *value;
} PhilatelistTag;

GQuark philatelist_tag_error_quark(void);

void philatelist_tag_free(PhilatelistTag *tag);

gboolean philatelist_tag_attach_to_stamp(const PhilatelistConfig *config,
                                         gint64 stamp_id,
                                         const gchar *category,
                                         const gchar *value,
                                         gint64 *tag_id,
                                         GError **error);

GPtrArray *philatelist_tag_list_for_stamp(const PhilatelistConfig *config,
                                          gint64 stamp_id,
                                          GError **error);

GPtrArray *philatelist_tag_list_all(const PhilatelistConfig *config,
                                    GError **error);

gboolean philatelist_tag_find(const PhilatelistConfig *config,
                              const gchar *category,
                              const gchar *value,
                              PhilatelistTag **tag,
                              GError **error);

GPtrArray *philatelist_tag_list_public_stamps(const PhilatelistConfig *config,
                                              const gchar *category,
                                              const gchar *value,
                                              GError **error);

G_END_DECLS

#endif
