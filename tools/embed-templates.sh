#!/bin/sh
set -eu

prefix="$1"
out="$2"
shift 2

tmp="${out}.tmp"

{
  echo '#include "templates_builtin.h"'
  echo
  echo 'static const PhilatelistBuiltinTemplate builtin_templates[] = {'

  for file in "$@"; do
    logical_name="${file#$prefix/}"
    size="$(wc -c < "$file" | tr -d ' ')"
    signature="$(cksum < "$file" | awk '{print $1}')"

    echo "  {"
    printf '    "%s",\n' "$logical_name"
    awk '
      BEGIN { print "    " }
      {
        gsub(/\\/, "\\\\");
        gsub(/"/, "\\\"");
        printf "\"%s\\n\"\n    ", $0;
      }
      END {
        if (NR == 0) {
          print "\"\"";
        }
      }
    ' "$file"
    printf ',\n    %s,\n    %sULL\n' "$size" "$signature"
    echo '  },'
  done

  echo '  { NULL, NULL, 0, 0 }'
  echo '};'
  echo
  echo 'const PhilatelistBuiltinTemplate *'
  echo 'philatelist_template_builtin_lookup(const gchar *name)'
  echo '{'
  echo '  for (guint i = 0; builtin_templates[i].name != NULL; i++) {'
  echo '    if (g_strcmp0(builtin_templates[i].name, name) == 0) {'
  echo '      return &builtin_templates[i];'
  echo '    }'
  echo '  }'
  echo
  echo '  return NULL;'
  echo '}'
} > "$tmp"

mv "$tmp" "$out"
