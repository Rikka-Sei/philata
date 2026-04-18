AM_CPPFLAGS = \
	-I$(top_srcdir)/include \
	$(PHILATELIST_DEPS_CFLAGS)

bin_PROGRAMS = \
	philatelist-migrate \
	philatelistd

noinst_LTLIBRARIES = libphilatelist.la

libphilatelist_la_SOURCES = \
	config.c \
	db.c \
	db_mariadb.c \
	db_sqlite.c \
	gemini_server.c \
	http_server.c \
	input.c \
	migrate.c \
	render.c \
	routes.c

nobase_noinst_HEADERS = \
	$(top_srcdir)/include/philatelist/config.h \
	$(top_srcdir)/include/philatelist/db.h \
	$(top_srcdir)/include/philatelist/gemini_server.h \
	$(top_srcdir)/include/philatelist/http_server.h \
	$(top_srcdir)/include/philatelist/input.h \
	$(top_srcdir)/include/philatelist/migrate.h \
	$(top_srcdir)/include/philatelist/render.h \
	$(top_srcdir)/include/philatelist/routes.h

philatelist_migrate_SOURCES = cli_migrate.c
philatelist_migrate_LDADD = \
	libphilatelist.la \
	$(PHILATELIST_DEPS_LIBS)

philatelistd_SOURCES = main.c
philatelistd_LDADD = \
	libphilatelist.la \
	$(PHILATELIST_DEPS_LIBS)
