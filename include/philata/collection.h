#ifndef PHILATA_COLLECTION_H
#define PHILATA_COLLECTION_H

#include <glib.h>

#include "philata/config.h"

G_BEGIN_DECLS

#define PHILATA_COLLECTION_ERROR philata_collection_error_quark()

typedef enum {
  PHILATA_COLLECTION_ERROR_INVALID_SLUG,
  PHILATA_COLLECTION_ERROR_INVALID_TITLE,
  PHILATA_COLLECTION_ERROR_INVALID_DESCRIPTION,
  PHILATA_COLLECTION_ERROR_ALREADY_EXISTS,
  PHILATA_COLLECTION_ERROR_NOT_FOUND
} PhilataCollectionError;

typedef struct {
  gint64 id;
  gchar *slug;
  gchar *title;
  gchar *description;
  gboolean is_public;
} PhilataCollection;

typedef struct {
  gint64 id;
  gint64 collection_id;
  gchar *slug;
  gchar *title;
  gchar *description;
  gboolean is_public;
  gchar *revision_action;
  gchar *recorded_at;
} PhilataCollectionRevision;

GQuark philata_collection_error_quark(void);

void philata_collection_free(PhilataCollection *collection);
void philata_collection_revision_free(PhilataCollectionRevision *revision);

gboolean philata_collection_create(const PhilataConfig *config,
                                       const gchar *slug,
                                       const gchar *title,
                                       const gchar *description,
                                       gboolean is_public,
                                       gint64 *collection_id,
                                       GError **error);

gboolean philata_collection_update(const PhilataConfig *config,
                                       const gchar *current_slug,
                                       const gchar *new_slug,
                                       const gchar *title,
                                       const gchar *description,
                                       gboolean is_public,
                                       gboolean *updated,
                                       GError **error);

gboolean philata_collection_delete(const PhilataConfig *config,
                                       const gchar *slug,
                                       gboolean *deleted,
                                       GError **error);

GPtrArray *philata_collection_revision_list(const PhilataConfig *config,
                                                const gchar *slug,
                                                GError **error);

gboolean philata_collection_restore_revision(const PhilataConfig *config,
                                                 gint64 revision_id,
                                                 gboolean *restored,
                                                 GError **error);

GPtrArray *philata_collection_list_public(const PhilataConfig *config,
                                              GError **error);

GPtrArray *philata_collection_list_all(const PhilataConfig *config,
                                           GError **error);

gboolean philata_collection_get_public_by_slug(const PhilataConfig *config,
                                                   const gchar *slug,
                                                   PhilataCollection **collection,
                                                   GError **error);

gboolean philata_collection_get_by_slug(const PhilataConfig *config,
                                            const gchar *slug,
                                            PhilataCollection **collection,
                                            GError **error);

gboolean philata_collection_get_by_id(const PhilataConfig *config,
                                          gint64 collection_id,
                                          PhilataCollection **collection,
                                          GError **error);

G_END_DECLS

#endif
