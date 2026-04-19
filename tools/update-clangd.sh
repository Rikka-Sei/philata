#!/bin/sh
set -eu

out_path="${1:-.clangd}"
compiler_name="${CC:-clang}"
tmp_path="${out_path}.tmp"

if command -v "$compiler_name" >/dev/null 2>&1; then
  compiler_path="$(command -v "$compiler_name")"
else
  compiler_path="$compiler_name"
fi

resource_dir="$("$compiler_path" -print-resource-dir 2>/dev/null || true)"
if [ -z "$resource_dir" ] && command -v clang >/dev/null 2>&1; then
  compiler_path="$(command -v clang)"
  resource_dir="$("$compiler_path" -print-resource-dir 2>/dev/null || true)"
fi

if [ -z "$resource_dir" ]; then
  echo "无法自动获取 clang resource-dir" >&2
  exit 1
fi

cat > "$tmp_path" <<EOF
CompileFlags:
  Remove:
    - -W*
    - -resource-dir=*
  Add:
    # 让 clangd 跟随当前编译器的真实标准头目录，避免 Nix + Darwin 下丢失 stdarg.h。
    - -resource-dir=${resource_dir}
EOF

mv "$tmp_path" "$out_path"
