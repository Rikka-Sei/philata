#ifndef PHILATA_SEARCH_H
#define PHILATA_SEARCH_H

#include <glib.h>

#include "philata/collection.h"
#include "philata/config.h"
#include "philata/stamp.h"

G_BEGIN_DECLS

#define PHILATA_SEARCH_ERROR philata_search_error_quark()

typedef enum {
  PHILATA_SEARCH_ERROR_INVALID_QUERY
} PhilataSearchError;

typedef struct {
  gchar *query;
  GPtrArray *collections;
  GPtrArray *stamps;
  guint total;        /* stamps 命中去重后总数（跨所有页） */
  guint page;         /* 当前页码，从 1 开始 */
  guint page_size;    /* 每页条数 */
  guint total_pages;  /* 总页数 */
} PhilataSearchResults;

GQuark philata_search_error_quark(void);

void philata_search_results_free(PhilataSearchResults *results);
gboolean philata_search_public(const PhilataConfig *config,
                                   const gchar *query,
                                   guint page,
                                   guint page_size,
                                   PhilataSearchResults **results,
                                   GError **error);

G_END_DECLS

#endif
