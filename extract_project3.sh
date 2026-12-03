#!/usr/bin/env bash
# Run from the root of the final-project starter repository.
set -euo pipefail
if [[ ! -f CMakeLists.txt || ! -d include || ! -d src ]]; then
  echo 'Run this from the final-project repository root.' >&2
  exit 1
fi
repo='https://github.com/biruk-e/ece309_project3.git'
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
git clone --quiet --depth 1 --branch main "$repo" "$tmp/project3"
files=(
  include/tools/tool_registry.h
  src/tools/tool_registry.cpp
  src/tools/workspace.cpp
  src/tools/calculator_eval.cpp
)
for file in "${files[@]}"; do
  test -f "$tmp/project3/$file"
done
for file in "${files[@]}"; do
  mkdir -p "$(dirname "$file")"
  cp -- "$tmp/project3/$file" "$file"
  printf 'Copied %s\n' "$file"
done
printf '\nProject 3 source commit: %s\n' "$(git -C "$tmp/project3" rev-parse HEAD)"
printf 'Configure with: cmake -S . -B build -DUSE_P2_REFERENCE=ON -DUSE_P3_REFERENCE=OFF\n'
