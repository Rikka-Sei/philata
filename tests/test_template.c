#include <glib.h>
#include <glib/gstdio.h>

#include "philata/template.h"

static gchar *
write_template_file(const gchar *dir,
                    const gchar *relative_path,
                    const gchar *contents)
{
  gchar *path = g_build_filename(dir, relative_path, NULL);
  gchar *parent = g_path_get_dirname(path);

  g_assert_cmpint(g_mkdir_with_parents(parent, 0700), ==, 0);
  g_assert_true(g_file_set_contents(path, contents, -1, NULL));
  g_free(parent);
  return path;
}

static PhilataTemplateValue *
build_context(void)
{
  PhilataTemplateValue *root = philata_template_value_new_object();
  PhilataTemplateValue *user = philata_template_value_new_object();
  PhilataTemplateValue *site = philata_template_value_new_object();
  PhilataTemplateValue *items = philata_template_value_new_list();

  philata_template_value_object_set_take(user, "name",
                                             philata_template_value_new_string("Alice <Admin>"));
  philata_template_value_object_set_take(root, "user", user);
  philata_template_value_object_set_take(root, "show_flag",
                                             philata_template_value_new_bool(TRUE));
  philata_template_value_list_append_take(items,
                                              philata_template_value_new_string("One"));
  philata_template_value_list_append_take(items,
                                              philata_template_value_new_string("Two"));
  philata_template_value_object_set_take(root, "items", items);
  philata_template_value_object_set_take(site, "title",
                                             philata_template_value_new_string("Philata"));
  philata_template_value_object_set_take(root, "site", site);

  return root;
}

static void
test_renders_variables_conditions_loops_and_includes(void)
{
  PhilataTemplateConfig config;
  PhilataTemplateEngine *engine = NULL;
  PhilataTemplateValue *context = NULL;
  gchar *root_dir = g_dir_make_tmp("philata-template-XXXXXX", NULL);
  gchar *main_template = NULL;
  gchar *part_template = NULL;
  gchar *rendered = NULL;
  GError *error = NULL;

  g_assert_nonnull(root_dir);
  main_template = write_template_file(root_dir,
                                      "main.tpl",
                                      "Hello [[ user.name ]]! [% if show_flag %]Shown[% endif %] "
                                      "[% for item in items %]([[ item ]])[% endfor %] "
                                      "[% include \"part.tpl\" %]");
  part_template = write_template_file(root_dir, "part.tpl", "Site=[[ site.title ]]");

  philata_template_config_init_defaults(&config);
  g_ptr_array_add(config.system_dirs, g_strdup(root_dir));
  engine = philata_template_engine_new(&config, &error);
  g_assert_no_error(error);
  g_assert_nonnull(engine);

  context = build_context();
  rendered = philata_template_engine_render(engine,
                                                "main.tpl",
                                                context,
                                                NULL,
                                                PHILATA_TEMPLATE_ESCAPE_HTML,
                                                &error);
  g_assert_no_error(error);
  g_assert_nonnull(g_strstr_len(rendered, -1, "Alice &lt;Admin&gt;"));
  g_assert_nonnull(g_strstr_len(rendered, -1, "Shown"));
  g_assert_nonnull(g_strstr_len(rendered, -1, "(One)(Two)"));
  g_assert_nonnull(g_strstr_len(rendered, -1, "Site=Philata"));

  g_free(rendered);
  philata_template_value_free(context);
  philata_template_engine_free(engine);
  philata_template_config_clear(&config);
  g_assert_cmpint(g_remove(main_template), ==, 0);
  g_assert_cmpint(g_remove(part_template), ==, 0);
  g_assert_cmpint(g_rmdir(root_dir), ==, 0);
  g_free(main_template);
  g_free(part_template);
  g_free(root_dir);
}

static void
test_user_override_precedes_builtin_templates(void)
{
  PhilataTemplateConfig config;
  PhilataTemplateEngine *engine = NULL;
  PhilataTemplateValue *context = philata_template_value_new_object();
  PhilataTemplateValue *site = philata_template_value_new_object();
  gchar *override_root = g_dir_make_tmp("philata-template-override-XXXXXX", NULL);
  gchar *override_public = NULL;
  gchar *override_template = NULL;
  gchar *rendered = NULL;
  GError *error = NULL;

  g_assert_nonnull(override_root);
  override_public = g_build_filename(override_root, "public", NULL);
  g_assert_cmpint(g_mkdir_with_parents(override_public, 0700), ==, 0);
  override_template = g_build_filename(override_public, "home.html.tpl", NULL);
  g_assert_true(g_file_set_contents(override_template,
                                    "<html><body>Override [[ site.title ]]</body></html>",
                                    -1,
                                    NULL));

  philata_template_value_object_set_take(site, "title",
                                             philata_template_value_new_string("From Override"));
  philata_template_value_object_set_take(context, "site", site);

  philata_template_config_init_defaults(&config);
  config.user_override_dir = g_strdup(override_root);
  engine = philata_template_engine_new(&config, &error);
  g_assert_no_error(error);
  g_assert_nonnull(engine);

  rendered = philata_template_engine_render(engine,
                                                "public/home.html.tpl",
                                                context,
                                                NULL,
                                                PHILATA_TEMPLATE_ESCAPE_HTML,
                                                &error);
  g_assert_no_error(error);
  g_assert_nonnull(g_strstr_len(rendered, -1, "Override From Override"));

  g_free(rendered);
  philata_template_value_free(context);
  philata_template_engine_free(engine);
  philata_template_config_clear(&config);
  g_assert_cmpint(g_remove(override_template), ==, 0);
  g_assert_cmpint(g_rmdir(override_public), ==, 0);
  g_assert_cmpint(g_rmdir(override_root), ==, 0);
  g_free(override_template);
  g_free(override_public);
  g_free(override_root);
}

static void
test_external_change_invalidates_render_cache(void)
{
  PhilataTemplateConfig config;
  PhilataTemplateEngine *engine = NULL;
  PhilataTemplateValue *context = philata_template_value_new_object();
  gchar *root_dir = g_dir_make_tmp("philata-template-cache-XXXXXX", NULL);
  gchar *template_path = NULL;
  gchar *first = NULL;
  gchar *second = NULL;
  GError *error = NULL;

  g_assert_nonnull(root_dir);
  template_path = write_template_file(root_dir, "page.tpl", "Version A");

  philata_template_config_init_defaults(&config);
  g_ptr_array_add(config.system_dirs, g_strdup(root_dir));
  config.render_cache_ttl_sec = 600;
  engine = philata_template_engine_new(&config, &error);
  g_assert_no_error(error);
  g_assert_nonnull(engine);

  first = philata_template_engine_render(engine,
                                             "page.tpl",
                                             context,
                                             "page",
                                             PHILATA_TEMPLATE_ESCAPE_NONE,
                                             &error);
  g_assert_no_error(error);
  g_assert_cmpstr(first, ==, "Version A");

  g_usleep(1100000);
  g_assert_true(g_file_set_contents(template_path, "Version B", -1, NULL));
  second = philata_template_engine_render(engine,
                                              "page.tpl",
                                              context,
                                              "page",
                                              PHILATA_TEMPLATE_ESCAPE_NONE,
                                              &error);
  g_assert_no_error(error);
  g_assert_cmpstr(second, ==, "Version B");

  g_free(first);
  g_free(second);
  philata_template_value_free(context);
  philata_template_engine_free(engine);
  philata_template_config_clear(&config);
  g_assert_cmpint(g_remove(template_path), ==, 0);
  g_assert_cmpint(g_rmdir(root_dir), ==, 0);
  g_free(template_path);
  g_free(root_dir);
}

static void
test_rejects_path_escape_template_names(void)
{
  PhilataTemplateConfig config;
  PhilataTemplateEngine *engine = NULL;
  PhilataTemplateValue *context = philata_template_value_new_object();
  GError *error = NULL;

  philata_template_config_init_defaults(&config);
  engine = philata_template_engine_new(&config, &error);
  g_assert_no_error(error);
  g_assert_nonnull(engine);

  g_assert_null(philata_template_engine_render(engine,
                                                   "../secret.tpl",
                                                   context,
                                                   NULL,
                                                   PHILATA_TEMPLATE_ESCAPE_HTML,
                                                   &error));
  g_assert_error(error, PHILATA_TEMPLATE_ERROR, PHILATA_TEMPLATE_ERROR_INVALID_NAME);

  g_clear_error(&error);
  philata_template_value_free(context);
  philata_template_engine_free(engine);
  philata_template_config_clear(&config);
}

int
main(int argc, char **argv)
{
  g_test_init(&argc, &argv, NULL);

  g_test_add_func("/template/render/variables-conditions-loops-and-includes",
                  test_renders_variables_conditions_loops_and_includes);
  g_test_add_func("/template/loader/user-override-precedes-builtin",
                  test_user_override_precedes_builtin_templates);
  g_test_add_func("/template/cache/external-change-invalidates-render-cache",
                  test_external_change_invalidates_render_cache);
  g_test_add_func("/template/loader/rejects-path-escape-template-names",
                  test_rejects_path_escape_template_names);

  return g_test_run();
}
