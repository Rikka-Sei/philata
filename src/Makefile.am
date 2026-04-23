AM_CPPFLAGS = \
	-I$(top_srcdir)/src \
	-I$(top_srcdir)/include \
	$(PHILATELIST_DEPS_CFLAGS)

BUILTIN_TEMPLATE_FILES = \
	$(top_srcdir)/templates/builtin/admin/collection_form.html.tpl \
	$(top_srcdir)/templates/builtin/admin/collection_history.html.tpl \
	$(top_srcdir)/templates/builtin/admin/dashboard.html.tpl \
	$(top_srcdir)/templates/builtin/admin/login.html.tpl \
	$(top_srcdir)/templates/builtin/admin/share_created.html.tpl \
	$(top_srcdir)/templates/builtin/admin/share_form.html.tpl \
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

BUILT_SOURCES = templates_builtin.c

CLEANFILES = templates_builtin.c

bin_PROGRAMS = \
	philatelist-admin \
	philatelist-migrate \
	philatelistd

noinst_LTLIBRARIES = libphilatelist.la

libphilatelist_la_SOURCES = \
	auth.c \
	collection.c \
	config.c \
	gemini_server.c \
	http_server.c \
	image_policy.c \
	input.c \
	migrate.c \
	orm.c \
	render.c \
	routes.c \
	search.c \
	share.c \
	session.c \
	stamp.c \
	storage.c \
	tag.c \
	template.c \
	templates_builtin.c

nobase_noinst_HEADERS = \
	$(top_srcdir)/include/philatelist/auth.h \
	$(top_srcdir)/include/philatelist/collection.h \
	$(top_srcdir)/include/philatelist/config.h \
	$(top_srcdir)/include/philatelist/gemini_server.h \
	$(top_srcdir)/include/philatelist/http_server.h \
	$(top_srcdir)/include/philatelist/image_policy.h \
	$(top_srcdir)/include/philatelist/input.h \
	$(top_srcdir)/include/philatelist/migrate.h \
	$(top_srcdir)/include/philatelist/orm.h \
	$(top_srcdir)/include/philatelist/render.h \
	$(top_srcdir)/include/philatelist/routes.h \
	$(top_srcdir)/include/philatelist/search.h \
	$(top_srcdir)/include/philatelist/share.h \
	$(top_srcdir)/include/philatelist/session.h \
	$(top_srcdir)/include/philatelist/stamp.h \
	$(top_srcdir)/include/philatelist/storage.h \
	$(top_srcdir)/include/philatelist/tag.h \
	$(top_srcdir)/include/philatelist/template.h \
	$(top_srcdir)/src/templates_builtin.h

templates_builtin.c: $(top_srcdir)/tools/embed-templates.sh $(BUILTIN_TEMPLATE_FILES)
	$(SHELL) $(top_srcdir)/tools/embed-templates.sh $(top_srcdir)/templates/builtin $@ $(BUILTIN_TEMPLATE_FILES)

philatelist_admin_SOURCES = cli_admin.c
philatelist_admin_LDADD = \
	libphilatelist.la \
	$(PHILATELIST_DEPS_LIBS)

philatelist_migrate_SOURCES = cli_migrate.c
philatelist_migrate_LDADD = \
	libphilatelist.la \
	$(PHILATELIST_DEPS_LIBS)

philatelistd_SOURCES = main.c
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
