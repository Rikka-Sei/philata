#include "philatelist/collection.h"

#include "philatelist/input.h"
#include "philatelist/orm.h"

typedef struct {
  gchar *slug;
  gchar *title;
  gchar *description;
} NormalizedCollectionInput;

static void
normalized_collection_input_clear(NormalizedCollectionInput *input)
{
  if (input == NULL) {
    return;
  }

  g_free(input->slug);
  g_free(input->title);
  g_free(input->description);
}

static gboolean
slug_is_valid(const gchar *slug)
{
  if (slug == NULL || slug[0] == '\0') {
    return FALSE;
  }

  for (const gchar *cursor = slug; *cursor != '\0'; cursor++) {
    if (!(g_ascii_islower(*cursor) || g_ascii_isdigit(*cursor) || *cursor == '-')) {
      return FALSE;
    }
  }

  return TRUE;
}

static gboolean
normalize_description(const gchar *raw_description,
                      gchar **normalized_description,
                      GError **error)
{
  gchar *description = NULL;

  if (raw_description == NULL) {
    *normalized_description = g_strdup("");
    return TRUE;
  }

  if (!g_utf8_validate(raw_description, -1, NULL)) {
    g_set_error(error,
                PHILATELIST_COLLECTION_ERROR,
                PHILATELIST_COLLECTION_ERROR_INVALID_DESCRIPTION,
                "description must be valid UTF-8");
    return FALSE;
  }

  description = g_strstrip(g_strdup(raw_description));
  if (strlen(description) > 4096) {
    g_set_error(error,
                PHILATELIST_COLLECTION_ERROR,
                PHILATELIST_COLLECTION_ERROR_INVALID_DESCRIPTION,
                "description is too long");
    g_free(description);
    return FALSE;
  }

  *normalized_description = description;
  return TRUE;
}

static gboolean
normalize_collection_input(const gchar *slug,
                           const gchar *title,
                           const gchar *description,
                           NormalizedCollectionInput *normalized,
                           GError **error)
{
  GError *local_error = NULL;

  memset(normalized, 0, sizeof(*normalized));

  if (!philatelist_input_normalize(slug, 128, &normalized->slug, &local_error)) {
    g_set_error(error,
                PHILATELIST_COLLECTION_ERROR,
                PHILATELIST_COLLECTION_ERROR_INVALID_SLUG,
                "%s",
                local_error != NULL ? local_error->message : "invalid slug");
    g_clear_error(&local_error);
    return FALSE;
  }

  if (!slug_is_valid(normalized->slug)) {
    g_set_error(error,
                PHILATELIST_COLLECTION_ERROR,
                PHILATELIST_COLLECTION_ERROR_INVALID_SLUG,
                "slug must only contain lowercase letters, digits, and hyphens");
    normalized_collection_input_clear(normalized);
    return FALSE;
  }

  if (!philatelist_input_normalize(title, 255, &normalized->title, &local_error)) {
    g_set_error(error,
                PHILATELIST_COLLECTION_ERROR,
                PHILATELIST_COLLECTION_ERROR_INVALID_TITLE,
                "%s",
                local_error != NULL ? local_error->message : "invalid title");
    g_clear_error(&local_error);
    normalized_collection_input_clear(normalized);
    return FALSE;
  }

  if (!normalize_description(description, &normalized->description, error)) {
    normalized_collection_input_clear(normalized);
    return FALSE;
  }

  return TRUE;
}

static PhilatelistCollection *
collection_from_model_row(GdaDataModel *model,
                          gint row,
                          GError **error)
{
  const GValue *id_value = NULL;
  const GValue *slug_value = NULL;
  const GValue *title_value = NULL;
  const GValue *description_value = NULL;
  const GValue *public_value = NULL;
  PhilatelistCollection *collection = NULL;

  id_value = gda_data_model_get_value_at(model, 0, row, error);
  slug_value = gda_data_model_get_value_at(model, 1, row, error);
  title_value = gda_data_model_get_value_at(model, 2, row, error);
  description_value = gda_data_model_get_value_at(model, 3, row, error);
  public_value = gda_data_model_get_value_at(model, 4, row, error);
  if (id_value == NULL || slug_value == NULL || title_value == NULL ||
      description_value == NULL || public_value == NULL) {
    return NULL;
  }

  collection = g_new0(PhilatelistCollection, 1);
  collection->id = philatelist_orm_value_as_int64(id_value);
  collection->slug = philatelist_orm_value_dup_string(slug_value);
  collection->title = philatelist_orm_value_dup_string(title_value);
  collection->description = philatelist_orm_value_dup_string(description_value);
  collection->is_public = philatelist_orm_value_as_int64(public_value) != 0;
  return collection;
}

static GPtrArray *
collection_list_from_model(GdaDataModel *model,
                           GError **error)
{
  GPtrArray *collections = g_ptr_array_new_with_free_func((GDestroyNotify) philatelist_collection_free);

  for (gint row = 0; row < gda_data_model_get_n_rows(model); row++) {
    PhilatelistCollection *collection = collection_from_model_row(model, row, error);
    if (collection == NULL) {
      g_ptr_array_unref(collections);
      return NULL;
    }
    g_ptr_array_add(collections, collection);
  }

  return collections;
}

GQuark
philatelist_collection_error_quark(void)
{
  return g_quark_from_static_string("philatelist-collection-error");
}

void
philatelist_collection_free(PhilatelistCollection *collection)
{
  if (collection == NULL) {
    return;
  }

  g_free(collection->slug);
  g_free(collection->title);
  g_free(collection->description);
  g_free(collection);
}

gboolean
philatelist_collection_create(const PhilatelistConfig *config,
                              const gchar *slug,
                              const gchar *title,
                              const gchar *description,
                              gboolean is_public,
                              gint64 *collection_id,
                              GError **error)
{
  NormalizedCollectionInput input;
  PhilatelistOrm *orm = NULL;
  GdaStatement *stmt = NULL;
  GdaSet *params = NULL;
  PhilatelistCollection *existing = NULL;
  gint changed = 0;
  gboolean ok = FALSE;

  if (collection_id != NULL) {
    *collection_id = 0;
  }

  if (!normalize_collection_input(slug, title, description, &input, error)) {
    return FALSE;
  }

  orm = philatelist_orm_open(config, error);
  if (orm == NULL) {
    normalized_collection_input_clear(&input);
    return FALSE;
  }

  if (!philatelist_collection_get_by_slug(config, input.slug, &existing, error)) {
    philatelist_orm_close(orm);
    normalized_collection_input_clear(&input);
    return FALSE;
  }
  if (existing != NULL) {
    philatelist_collection_free(existing);
    g_set_error(error,
                PHILATELIST_COLLECTION_ERROR,
                PHILATELIST_COLLECTION_ERROR_ALREADY_EXISTS,
                "collection slug already exists: %s",
                input.slug);
    philatelist_orm_close(orm);
    normalized_collection_input_clear(&input);
    return FALSE;
  }

  stmt = philatelist_orm_parse_statement(orm,
                                         "INSERT INTO collections(slug, title, description, is_public) "
                                         "VALUES (##slug::gchararray, ##title::gchararray, ##description::gchararray, ##is_public::gint)",
                                         &params,
                                         error);
  if (stmt != NULL &&
      gda_set_set_holder_value(params, error, "slug", input.slug, NULL) &&
      gda_set_set_holder_value(params, error, "title", input.title, NULL) &&
      gda_set_set_holder_value(params, error, "description", input.description, NULL) &&
      gda_set_set_holder_value(params, error, "is_public", is_public ? 1 : 0, NULL)) {
    changed = philatelist_orm_statement_execute_non_select(orm, stmt, params, error);
  }

  if (params != NULL) {
    g_object_unref(params);
  }
  if (stmt != NULL) {
    g_object_unref(stmt);
  }

  if (changed == 1) {
    PhilatelistCollection *created = NULL;
    if (philatelist_collection_get_by_slug(config, input.slug, &created, error) && created != NULL) {
      if (collection_id != NULL) {
        *collection_id = created->id;
      }
      philatelist_collection_free(created);
      ok = TRUE;
    }
  }

  philatelist_orm_close(orm);
  normalized_collection_input_clear(&input);
  return ok;
}

GPtrArray *
philatelist_collection_list_public(const PhilatelistConfig *config,
                                   GError **error)
{
  PhilatelistOrm *orm = philatelist_orm_open(config, error);
  GdaDataModel *model = NULL;
  GPtrArray *collections = NULL;

  if (orm == NULL) {
    return NULL;
  }

  model = philatelist_orm_execute_select(orm,
                                         "SELECT id, slug, title, description, is_public "
                                         "FROM collections WHERE is_public = 1 ORDER BY id ASC",
                                         error);
  if (model != NULL) {
    collections = collection_list_from_model(model, error);
    g_object_unref(model);
  }

  philatelist_orm_close(orm);
  return collections;
}

GPtrArray *
philatelist_collection_list_all(const PhilatelistConfig *config,
                                GError **error)
{
  PhilatelistOrm *orm = philatelist_orm_open(config, error);
  GdaDataModel *model = NULL;
  GPtrArray *collections = NULL;

  if (orm == NULL) {
    return NULL;
  }

  model = philatelist_orm_execute_select(orm,
                                         "SELECT id, slug, title, description, is_public FROM collections ORDER BY id ASC",
                                         error);
  if (model != NULL) {
    collections = collection_list_from_model(model, error);
    g_object_unref(model);
  }

  philatelist_orm_close(orm);
  return collections;
}

gboolean
philatelist_collection_get_public_by_slug(const PhilatelistConfig *config,
                                          const gchar *slug,
                                          PhilatelistCollection **collection,
                                          GError **error)
{
  gchar *normalized_slug = NULL;
  PhilatelistOrm *orm = NULL;
  GdaStatement *stmt = NULL;
  GdaSet *params = NULL;
  GdaDataModel *model = NULL;

  g_return_val_if_fail(collection != NULL, FALSE);
  *collection = NULL;

  if (!philatelist_input_normalize(slug, 128, &normalized_slug, error)) {
    return FALSE;
  }

  orm = philatelist_orm_open(config, error);
  if (orm == NULL) {
    g_free(normalized_slug);
    return FALSE;
  }

  stmt = philatelist_orm_parse_statement(orm,
                                         "SELECT id, slug, title, description, is_public "
                                         "FROM collections WHERE slug = ##slug::gchararray AND is_public = 1 LIMIT 1",
                                         &params,
                                         error);
  if (stmt != NULL &&
      gda_set_set_holder_value(params, error, "slug", normalized_slug, NULL)) {
    model = philatelist_orm_statement_execute_select(orm, stmt, params, error);
  }

  if (model != NULL && gda_data_model_get_n_rows(model) > 0) {
    *collection = collection_from_model_row(model, 0, error);
    g_object_unref(model);
  } else if (model != NULL) {
    g_object_unref(model);
  }

  if (params != NULL) {
    g_object_unref(params);
  }
  if (stmt != NULL) {
    g_object_unref(stmt);
  }
  philatelist_orm_close(orm);
  g_free(normalized_slug);
  return error == NULL || *error == NULL;
}

gboolean
philatelist_collection_get_by_slug(const PhilatelistConfig *config,
                                   const gchar *slug,
                                   PhilatelistCollection **collection,
                                   GError **error)
{
  gchar *normalized_slug = NULL;
  PhilatelistOrm *orm = NULL;
  GdaStatement *stmt = NULL;
  GdaSet *params = NULL;
  GdaDataModel *model = NULL;

  g_return_val_if_fail(collection != NULL, FALSE);
  *collection = NULL;

  if (!philatelist_input_normalize(slug, 128, &normalized_slug, error)) {
    return FALSE;
  }

  orm = philatelist_orm_open(config, error);
  if (orm == NULL) {
    g_free(normalized_slug);
    return FALSE;
  }

  stmt = philatelist_orm_parse_statement(orm,
                                         "SELECT id, slug, title, description, is_public "
                                         "FROM collections WHERE slug = ##slug::gchararray LIMIT 1",
                                         &params,
                                         error);
  if (stmt != NULL &&
      gda_set_set_holder_value(params, error, "slug", normalized_slug, NULL)) {
    model = philatelist_orm_statement_execute_select(orm, stmt, params, error);
  }

  if (model != NULL && gda_data_model_get_n_rows(model) > 0) {
    *collection = collection_from_model_row(model, 0, error);
    g_object_unref(model);
  } else if (model != NULL) {
    g_object_unref(model);
  }

  if (params != NULL) {
    g_object_unref(params);
  }
  if (stmt != NULL) {
    g_object_unref(stmt);
  }
  philatelist_orm_close(orm);
  g_free(normalized_slug);
  return error == NULL || *error == NULL;
}

gboolean
philatelist_collection_get_by_id(const PhilatelistConfig *config,
                                 gint64 collection_id,
                                 PhilatelistCollection **collection,
                                 GError **error)
{
  PhilatelistOrm *orm = philatelist_orm_open(config, error);
  GdaStatement *stmt = NULL;
  GdaSet *params = NULL;
  GdaDataModel *model = NULL;

  g_return_val_if_fail(collection != NULL, FALSE);
  *collection = NULL;

  if (orm == NULL) {
    return FALSE;
  }

  stmt = philatelist_orm_parse_statement(orm,
                                         "SELECT id, slug, title, description, is_public "
                                         "FROM collections WHERE id = ##id::gint64 LIMIT 1",
                                         &params,
                                         error);
  if (stmt != NULL &&
      gda_set_set_holder_value(params, error, "id", collection_id, NULL)) {
    model = philatelist_orm_statement_execute_select(orm, stmt, params, error);
  }

  if (model != NULL && gda_data_model_get_n_rows(model) > 0) {
    *collection = collection_from_model_row(model, 0, error);
    g_object_unref(model);
  } else if (model != NULL) {
    g_object_unref(model);
  }

  if (params != NULL) {
    g_object_unref(params);
  }
  if (stmt != NULL) {
    g_object_unref(stmt);
  }
  philatelist_orm_close(orm);
  return error == NULL || *error == NULL;
}
