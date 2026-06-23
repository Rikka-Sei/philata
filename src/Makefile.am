AM_CPPFLAGS = \
	-I$(srcdir)/core \
	-I$(srcdir)/domain \
	-I$(srcdir)/repo \
	-I$(srcdir)/server \
	-I$(srcdir)/cli \
	-I$(top_srcdir)/include \
	$(PHILATA_DEPS_CFLAGS) \
	$(MAGICKWAND_CFLAGS)

BUILTIN_TEMPLATE_FILES = \
	$(top_srcdir)/templates/builtin/admin/backup.html.tpl \
	$(top_srcdir)/templates/builtin/admin/settings.html.tpl \
	$(top_srcdir)/templates/builtin/admin/collection_form.html.tpl \
	$(top_srcdir)/templates/builtin/admin/collection_history.html.tpl \
	$(top_srcdir)/templates/builtin/admin/comments.html.tpl \
	$(top_srcdir)/templates/builtin/admin/dashboard.html.tpl \
	$(top_srcdir)/templates/builtin/admin/login.html.tpl \
	$(top_srcdir)/templates/builtin/admin/share_created.html.tpl \
	$(top_srcdir)/templates/builtin/admin/share_form.html.tpl \
	$(top_srcdir)/templates/builtin/admin/share_list.html.tpl \
	$(top_srcdir)/templates/builtin/admin/stamp_exif_form.html.tpl \
	$(top_srcdir)/templates/builtin/admin/stamp_form.html.tpl \
	$(top_srcdir)/templates/builtin/admin/stamp_edit.html.tpl \
	$(top_srcdir)/templates/builtin/admin/tag_form.html.tpl \
	$(top_srcdir)/templates/builtin/partials/footer.html.tpl \
	$(top_srcdir)/templates/builtin/partials/header.html.tpl \
	$(top_srcdir)/templates/builtin/partials/theme.css.tpl \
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
	philata-admin \
	philata-backup \
	philata-migrate \
	philatad

noinst_LTLIBRARIES = libphilata.la

libphilata_la_SOURCES = \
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
	domain/auth.c \
	domain/session.c \
	domain/collection.c \
	domain/stamp.c \
	domain/tag.c \
	domain/search.c \
	domain/share.c \
	domain/comment.c \
	domain/settings.c \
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
	$(top_srcdir)/include/philata/auth.h \
	$(top_srcdir)/include/philata/backup.h \
	$(top_srcdir)/include/philata/collection.h \
	$(top_srcdir)/include/philata/comment.h \
	$(top_srcdir)/include/philata/config.h \
	$(top_srcdir)/include/philata/exif.h \
	$(top_srcdir)/include/philata/gemini_server.h \
	$(top_srcdir)/include/philata/http_server.h \
	$(top_srcdir)/include/philata/i18n.h \
	$(top_srcdir)/include/philata/image_policy.h \
	$(top_srcdir)/include/philata/input.h \
	$(top_srcdir)/include/philata/migrate.h \
	$(top_srcdir)/include/philata/orm.h \
	$(top_srcdir)/include/philata/rate_limit.h \
	$(top_srcdir)/include/philata/render.h \
	$(top_srcdir)/include/philata/routes.h \
	$(top_srcdir)/include/philata/search.h \
	$(top_srcdir)/include/philata/share.h \
	$(top_srcdir)/include/philata/session.h \
	$(top_srcdir)/include/philata/stamp.h \
	$(top_srcdir)/include/philata/storage.h \
	$(top_srcdir)/include/philata/tag.h \
	$(top_srcdir)/include/philata/template.h
# Note: templates_builtin.h is generated at build time,
# included from server/template.c via relative path.

server/templates_builtin.c: $(top_srcdir)/tools/embed-templates.sh $(BUILTIN_TEMPLATE_FILES)
	@mkdir -p server
	$(SHELL) $(top_srcdir)/tools/embed-templates.sh $(top_srcdir)/templates/builtin $@ $(BUILTIN_TEMPLATE_FILES)

libphilata_la_LIBADD = $(MAGICKWAND_LIBS)

philata_admin_SOURCES = cli/admin.c
philata_admin_LDADD = \
	libphilata.la \
	$(PHILATA_DEPS_LIBS)

philata_migrate_SOURCES = cli/migrate.c
philata_migrate_LDADD = \
	libphilata.la \
	$(PHILATA_DEPS_LIBS)

philata_backup_SOURCES = cli/backup.c
philata_backup_LDADD = \
	libphilata.la \
	$(PHILATA_DEPS_LIBS)

philatad_SOURCES = cli/main.c cli/app.c
philatad_LDADD = \
	libphilata.la \
	$(PHILATA_DEPS_LIBS)

# 生成 compile_commands.json 用于 LSP
compile_commands.json:
	@echo "正在生成 compile_commands.json..."
	@echo "[" > $@
	@first=true; \
	compiler="$$(command -v $(CC) 2>/dev/null || printf '%s' '$(CC)')"; \
	resource_dir="$$($$compiler -print-resource-dir)"; \
	for source in $(libphilata_la_SOURCES) $(philata_admin_SOURCES) $(philata_migrate_SOURCES) $(philatad_SOURCES); do \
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
