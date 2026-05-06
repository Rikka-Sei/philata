AC_PREREQ([2.71])
AC_INIT([philatelist], [0.1.0], [noreply@example.invalid])
AC_CONFIG_SRCDIR([src/core/input.c])
AC_CONFIG_HEADERS([config.h])
AC_CONFIG_MACRO_DIRS([m4])

AM_INIT_AUTOMAKE([foreign subdir-objects parallel-tests])
AM_SILENT_RULES([yes])

AC_PROG_CC
LT_INIT
PKG_PROG_PKG_CONFIG

PKG_CHECK_MODULES([PHILATELIST_DEPS], [
  glib-2.0
  gio-2.0
  libgda-5.0
  libgda-sqlite-5.0
  libgda-mysql-5.0
  libconfig
  libmicrohttpd
  sqlite3
  libsodium
])

PKG_CHECK_MODULES([MAGICKWAND], [MagickWand])

AC_SUBST([PHILATELIST_DEPS_CFLAGS])
AC_SUBST([PHILATELIST_DEPS_LIBS])
AC_SUBST([MAGICKWAND_CFLAGS])
AC_SUBST([MAGICKWAND_LIBS])

AC_CONFIG_FILES([
  Makefile
  src/Makefile
  tests/Makefile
])
AC_OUTPUT
