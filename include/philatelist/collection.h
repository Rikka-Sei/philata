#ifndef PHILATELIST_COLLECTION_H
#define PHILATELIST_COLLECTION_H

#include <glib.h>

#include "philatelist/config.h"

G_BEGIN_DECLS

#define PHILATELIST_COLLECTION_ERROR philatelist_collection_error_quark()

typedef enum {
  PHILATELIST_COLLECTION_ERROR_INVALID_SLUG,
  PHILATELIST_COLLECTION_ERROR_INVALID_TITLE,
  PHILATELIST_COLLECTION_ERROR_INVALID_DESCRIPTION,
  PHILATELIST_COLLECTION_ERROR_ALREADY_EXISTS,
  PHILATELIST_COLLECTION_ERROR_NOT_FOUND
} PhilatelistCollectionError;

typedef struct {
  gint64 id;
  gchar *slug;
  gchar *title;
  gchar *description;
  gboolean is_public;
} PhilatelistCollection;

typedef struct {
  gint64 id;
  gint64 collection_id;
  gchar *slug;
  gchar *title;
  gchar *description;
  gboolean is_public;
  gchar *revision_action;
  gchar *recorded_at;
} PhilatelistCollectionRevision;

GQuark philatelist_collection_error_quark(void);

void philatelist_collection_free(PhilatelistCollection *collection);
void philatelist_collection_revision_free(PhilatelistCollectionRevision *revision);

gboolean philatelist_collection_create(const PhilatelistConfig *config,
                                       const gchar *slug,
                                       const gchar *title,
                                       const gchar *description,
                                       gboolean is_public,
                                       gint64 *collection_id,
                                       GError **error);

gboolean philatelist_collection_update(const PhilatelistConfig *config,
                                       const gchar *current_slug,
                                       const gchar *new_slug,
                                       const gchar *title,
                                       const gchar *description,
                                       gboolean is_public,
                                       gboolean *updated,
                                       GError **error);

gboolean philatelist_collection_delete(const PhilatelistConfig *config,
                                       const gchar *slug,
                                       gboolean *deleted,
                                       GError **error);

GPtrArray *philatelist_collection_revision_list(const PhilatelistConfig *config,
                                                const gchar *slug,
                                                GError **error);

gboolean philatelist_collection_restore_revision(const PhilatelistConfig *config,
                                                 gint64 revision_id,
                                                 gboolean *restored,
                                                 GError **error);

GPtrArray *philatelist_collection_list_public(const PhilatelistConfig *config,
                                              GError **error);

GPtrArray *philatelist_collection_list_all(const PhilatelistConfig *config,
                                           GError **error);

gboolean philatelist_collection_get_public_by_slug(const PhilatelistConfig *config,
                                                   const gchar *slug,
                                                   PhilatelistCollection **collection,
                                                   GError **error);

gboolean philatelist_collection_get_by_slug(const PhilatelistConfig *config,
                                            const gchar *slug,
                                            PhilatelistCollection **collection,
                                            GError **error);

gboolean philatelist_collection_get_by_id(const PhilatelistConfig *config,
                                          gint64 collection_id,
                                          PhilatelistCollection **collection,
                                          GError **error);

G_END_DECLS

#endif
