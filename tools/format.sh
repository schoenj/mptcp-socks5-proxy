#!/bin/sh
set -eu

formatted_file="$(mktemp)"
trap 'rm -f "$formatted_file"' EXIT

for source_file in "$@"; do
    clang-format "$source_file" > "$formatted_file"
    cp "$formatted_file" "$source_file"
done
