#ifndef PHILATELIST_SEARCH_H
#define PHILATELIST_SEARCH_H

#include <glib.h>

#include "philatelist/collection.h"
#include "philatelist/config.h"
#include "philatelist/stamp.h"

G_BEGIN_DECLS

#define PHILATELIST_SEARCH_ERROR philatelist_search_error_quark()

typedef enum {
  PHILATELIST_SEARCH_ERROR_INVALID_QUERY
} PhilatelistSearchError;

typedef struct {
  gchar *query;
  GPtrArray *collections;
  GPtrArray *stamps;
} PhilatelistSearchResults;

GQuark philatelist_search_error_quark(void);

void philatelist_search_results_free(PhilatelistSearchResults *results);

gboolean philatelist_search_public(const PhilatelistConfig *config,
                                   const gchar *query,
                                   PhilatelistSearchResults **results,
                                   GError **error);

G_END_DECLS

#endif
