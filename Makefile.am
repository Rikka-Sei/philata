ACLOCAL_AMFLAGS = -I m4

EXTRA_DIST = \
	templates/builtin/admin/collection_form.html.tpl \
	templates/builtin/admin/collection_history.html.tpl \
	templates/builtin/admin/dashboard.html.tpl \
	templates/builtin/admin/share_created.html.tpl \
	templates/builtin/admin/share_form.html.tpl \
	templates/builtin/admin/stamp_form.html.tpl \
	templates/builtin/admin/tag_form.html.tpl \
	tools/update-clangd.sh \
	tools/embed-templates.sh \
	templates/builtin/admin/login.html.tpl \
	templates/builtin/partials/footer.html.tpl \
	templates/builtin/partials/header.html.tpl \
	templates/builtin/public/collection.gmi.tpl \
	templates/builtin/public/collection.html.tpl \
	templates/builtin/public/collections.gmi.tpl \
	templates/builtin/public/collections.html.tpl \
	templates/builtin/public/home.gmi.tpl \
	templates/builtin/public/home.html.tpl \
	templates/builtin/public/stamp.gmi.tpl \
	templates/builtin/public/stamp.html.tpl \
	templates/builtin/public/tag.gmi.tpl \
	templates/builtin/public/tag.html.tpl \
	templates/builtin/public/tags.gmi.tpl \
	templates/builtin/public/tags.html.tpl \
	templates/builtin/public/search.gmi.tpl \
	templates/builtin/public/search.html.tpl \
	templates/builtin/public/share_password.html.tpl \
	templates/builtin/public/shared_collection.html.tpl \
	templates/builtin/public/stamps.gmi.tpl

SUBDIRS = src tests

# 生成 compile_commands.json 用于 LSP
compile_commands.json:
	@echo "正在生成 compile_commands.json..."
	@$(MAKE) $(AM_MAKEFLAGS) -C src compile_commands.json
	@if [ -f src/compile_commands.json ]; then \
		if [ "$$(head -n 1 src/compile_commands.json)" = "[]" ]; then \
			cat src/compile_commands.json > $@; \
		else \
			echo "[" > $@; \
			tail -n +2 src/compile_commands.json | head -n -1 >> $@; \
			echo "]" >> $@; \
		fi; \
		rm -f src/compile_commands.json; \
	else \
		echo "[]" > $@; \
	fi
	@CC="$(CC)" $(SHELL) $(top_srcdir)/tools/update-clangd.sh $(top_srcdir)/.clangd

.PHONY: compile_commands.json
