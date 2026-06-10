AM_CPPFLAGS = \
	-I$(top_srcdir)/src/core \
	-I$(top_srcdir)/src/tmpl \
	-I$(top_srcdir)/src/domain \
	-I$(top_srcdir)/src/repo \
	-I$(top_srcdir)/src/server \
	-I$(top_srcdir)/src/cli \
	-I$(top_srcdir)/include \
	$(PHILATELIST_DEPS_CFLAGS) \
	$(MAGICKWAND_CFLAGS)

LDADD = \
	$(top_builddir)/src/libphilatelist.la \
	$(PHILATELIST_DEPS_LIBS) \
	$(MAGICKWAND_LIBS)

check_PROGRAMS = \
	test_auth \
	test_collection \
	test_config \
	test_gemini_server \
	test_http_server \
	test_image_policy \
	test_input \
	test_migrate \
	test_orm \
	test_render \
	test_routes \
	test_search \
	test_session \
	test_share \
	test_stamp \
	test_storage \
	test_tag \
	test_template \
	test_thumbnail \
	test_sql_boundary \
	test_tmpl_value \
	test_tmpl_lexer \
	test_upload_limits \
	test_log \
	test_comment \
	test_backup \
	test_rate_limit \
	test_exif \
	test_i18n

dist_noinst_SCRIPTS = \
	run_mariadb_integration.sh

TESTS = $(check_PROGRAMS) $(dist_noinst_SCRIPTS)

test_auth_SOURCES = test_auth.c
test_collection_SOURCES = test_collection.c
test_config_SOURCES = test_config.c
test_gemini_server_SOURCES = test_gemini_server.c
test_http_server_SOURCES = test_http_server.c
test_image_policy_SOURCES = test_image_policy.c
test_input_SOURCES = test_input.c
test_migrate_SOURCES = test_migrate.c
test_orm_SOURCES = test_orm.c
test_render_SOURCES = test_render.c
test_routes_SOURCES = test_routes.c
test_search_SOURCES = test_search.c
test_session_SOURCES = test_session.c
test_share_SOURCES = test_share.c
test_stamp_SOURCES = test_stamp.c
test_storage_SOURCES = test_storage.c
test_tag_SOURCES = test_tag.c
test_template_SOURCES = test_template.c
test_thumbnail_SOURCES = test_thumbnail.c
test_sql_boundary_SOURCES = test_sql_boundary.c
test_tmpl_value_SOURCES = test_tmpl_value.c
test_tmpl_lexer_SOURCES = test_tmpl_lexer.c
test_upload_limits_SOURCES = test_upload_limits.c
test_log_SOURCES = test_log.c
test_comment_SOURCES = test_comment.c
test_backup_SOURCES = test_backup.c
test_rate_limit_SOURCES = test_rate_limit.c
test_exif_SOURCES = test_exif.c
test_i18n_SOURCES = test_i18n.c
