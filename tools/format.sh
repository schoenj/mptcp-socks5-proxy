#!/bin/sh
set -eu

script_dir="$(CDPATH='' cd -- "$(dirname -- "$0")" && pwd)"
project_dir="$(dirname -- "$script_dir")"
llvm_version="$(tr -d '[:space:]' < "$project_dir/.llvm-version")"
clang_format="${CLANG_FORMAT:-clang-format-$llvm_version}"

if ! command -v "$clang_format" >/dev/null 2>&1; then
    echo "Required formatter not found: $clang_format" >&2
    exit 1
fi

formatted_file="$(mktemp)"
trap 'rm -f "$formatted_file"' EXIT

for source_file in "$@"; do
    "$clang_format" "$source_file" > "$formatted_file"
    cp "$formatted_file" "$source_file"
done
