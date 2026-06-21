AM_CPPFLAGS = \
	-I$(srcdir)/core \
	-I$(srcdir)/tmpl \
	-I$(srcdir)/domain \
	-I$(srcdir)/repo \
	-I$(srcdir)/server \
	-I$(srcdir)/cli \
	-I$(top_srcdir)/include \
	$(PHILATELIST_DEPS_CFLAGS) \
	$(MAGICKWAND_CFLAGS)

BUILTIN_TEMPLATE_FILES = \
	$(top_srcdir)/templates/builtin/admin/collection_form.html.tpl \
	$(top_srcdir)/templates/builtin/admin/collection_history.html.tpl \
	$(top_srcdir)/templates/builtin/admin/comments.html.tpl \
	$(top_srcdir)/templates/builtin/admin/dashboard.html.tpl \
	$(top_srcdir)/templates/builtin/admin/login.html.tpl \
	$(top_srcdir)/templates/builtin/admin/share_created.html.tpl \
	$(top_srcdir)/templates/builtin/admin/share_form.html.tpl \
	$(top_srcdir)/templates/builtin/admin/stamp_exif_form.html.tpl \
	$(top_srcdir)/templates/builtin/admin/stamp_form.html.tpl \
	$(top_srcdir)/templates/builtin/admin/tag_form.html.tpl \
	$(top_srcdir)/templates/builtin/partials/footer.html.tpl \
	$(top_srcdir)/templates/builtin/partials/header.html.tpl \
	$(top_srcdir)/templates/builtin/public/collection.gmi.tpl \
	$(top_srcdir)/templates/builtin/public/collection.html.tpl \
	$(top_srcdir)/templates/builtin/public/collections.gmi.tpl \
	$(top_srcdir)/templates/builtin/public/collections.html.tpl \
	$(top_srcdir)/templates/builtin/public/home.gmi.tpl \
	$(top_srcdir)/templates/builtin/public/home.html.tpl \
	$(top_srcdir)/templates/builtin/public/stamp.gmi.tpl \
	$(top_srcdir)/templates/builtin/public/stamp.html.tpl \
	$(top_srcdir)/templates/builtin/public/tag.gmi.tpl \
	$(top_srcdir)/templates/builtin/public/tag.html.tpl \
	$(top_srcdir)/templates/builtin/public/tags.gmi.tpl \
	$(top_srcdir)/templates/builtin/public/tags.html.tpl \
	$(top_srcdir)/templates/builtin/public/search.gmi.tpl \
	$(top_srcdir)/templates/builtin/public/search.html.tpl \
	$(top_srcdir)/templates/builtin/public/share_password.html.tpl \
	$(top_srcdir)/templates/builtin/public/shared_collection.html.tpl \
	$(top_srcdir)/templates/builtin/public/stamps.gmi.tpl

BUILT_SOURCES = server/templates_builtin.c

CLEANFILES = server/templates_builtin.c

bin_PROGRAMS = \
	philatelist-admin \
	philatelist-backup \
	philatelist-migrate \
	philatelistd

noinst_LTLIBRARIES = libphilatelist.la

libphilatelist_la_SOURCES = \
	core/config.c \
	core/backup.c \
	core/exif.c \
	core/i18n.c \
	core/input.c \
	core/log.c \
	core/rate_limit.c \
	core/orm.c \
	core/orm_pool.c \
	core/migrate.c \
	core/storage.c \
	core/thumbnail.c \
	tmpl/tmpl_value.c \
	tmpl/tmpl_lexer.c \
	tmpl/tmpl_ast.c \
	tmpl/tmpl_parser.c \
	tmpl/tmpl_resolver.c \
	tmpl/tmpl_renderer.c \
	tmpl/tmpl_engine.c \
	tmpl/tmpl_std.c \
	domain/auth.c \
	domain/session.c \
	domain/collection.c \
	domain/stamp.c \
	domain/tag.c \
	domain/search.c \
	domain/share.c \
	domain/comment.c \
	repo/auth_repo.c \
	repo/auth_repo.h \
	repo/session_repo.c \
	repo/session_repo.h \
	repo/collection_repo.c \
	repo/collection_repo.h \
	repo/stamp_repo.c \
	repo/stamp_repo.h \
	repo/tag_repo.c \
	repo/tag_repo.h \
	repo/search_repo.c \
	repo/search_repo.h \
	repo/share_repo.c \
	repo/share_repo.h \
	repo/comment_repo.c \
	repo/comment_repo.h \
	server/http.c \
	server/handler_public.c \
	server/handler_admin.c \
	server/upload.c \
	server/gemini.c \
	server/render.c \
	server/routes.c \
	server/image_policy.c \
	server/template.c \
	server/templates_builtin.c

nobase_noinst_HEADERS = \
	$(top_srcdir)/include/philatelist/auth.h \
	$(top_srcdir)/include/philatelist/backup.h \
	$(top_srcdir)/include/philatelist/collection.h \
	$(top_srcdir)/include/philatelist/comment.h \
	$(top_srcdir)/include/philatelist/config.h \
	$(top_srcdir)/include/philatelist/exif.h \
	$(top_srcdir)/include/philatelist/gemini_server.h \
	$(top_srcdir)/include/philatelist/http_server.h \
	$(top_srcdir)/include/philatelist/i18n.h \
	$(top_srcdir)/include/philatelist/image_policy.h \
	$(top_srcdir)/include/philatelist/input.h \
	$(top_srcdir)/include/philatelist/migrate.h \
	$(top_srcdir)/include/philatelist/orm.h \
	$(top_srcdir)/include/philatelist/rate_limit.h \
	$(top_srcdir)/include/philatelist/render.h \
	$(top_srcdir)/include/philatelist/routes.h \
	$(top_srcdir)/include/philatelist/search.h \
	$(top_srcdir)/include/philatelist/share.h \
	$(top_srcdir)/include/philatelist/session.h \
	$(top_srcdir)/include/philatelist/stamp.h \
	$(top_srcdir)/include/philatelist/storage.h \
	$(top_srcdir)/include/philatelist/tag.h \
	$(top_srcdir)/include/philatelist/template.h
# Note: templates_builtin.h is generated at build time,
# included from server/template.c via relative path.

server/templates_builtin.c: $(top_srcdir)/tools/embed-templates.sh $(BUILTIN_TEMPLATE_FILES)
	@mkdir -p server
	$(SHELL) $(top_srcdir)/tools/embed-templates.sh $(top_srcdir)/templates/builtin $@ $(BUILTIN_TEMPLATE_FILES)

libphilatelist_la_LIBADD = $(MAGICKWAND_LIBS)

philatelist_admin_SOURCES = cli/admin.c
philatelist_admin_LDADD = \
	libphilatelist.la \
	$(PHILATELIST_DEPS_LIBS)

philatelist_migrate_SOURCES = cli/migrate.c
philatelist_migrate_LDADD = \
	libphilatelist.la \
	$(PHILATELIST_DEPS_LIBS)

philatelist_backup_SOURCES = cli/backup.c
philatelist_backup_LDADD = \
	libphilatelist.la \
	$(PHILATELIST_DEPS_LIBS)

philatelistd_SOURCES = cli/main.c cli/app.c
philatelistd_LDADD = \
	libphilatelist.la \
	$(PHILATELIST_DEPS_LIBS)

# 生成 compile_commands.json 用于 LSP
compile_commands.json:
	@echo "正在生成 compile_commands.json..."
	@echo "[" > $@
	@first=true; \
	compiler="$$(command -v $(CC) 2>/dev/null || printf '%s' '$(CC)')"; \
	resource_dir="$$($$compiler -print-resource-dir)"; \
	for source in $(libphilatelist_la_SOURCES) $(philatelist_admin_SOURCES) $(philatelist_migrate_SOURCES) $(philatelistd_SOURCES); do \
		if [ -f "$$source" ]; then \
			if $$first; then \
				first=false; \
			else \
				echo "," >> $@; \
			fi; \
			echo "  {" >> $@; \
			echo "    \"directory\": \"$$(pwd)\"," >> $@; \
			echo "    \"command\": \"$$compiler -c -resource-dir=$$resource_dir $(DEFS) $(DEFAULT_INCLUDES) $(INCLUDES) $(AM_CPPFLAGS) $(CPPFLAGS) $$source\"," >> $@; \
			echo "    \"file\": \"$$(pwd)/$$source\"" >> $@; \
			echo -n "  }" >> $@; \
		fi; \
	done; \
	echo "" >> $@; \
	echo "]" >> $@

.PHONY: compile_commands.json
