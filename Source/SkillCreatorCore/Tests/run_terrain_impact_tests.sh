#!/bin/sh
# 用 g++ 編譯並執行地下深度帶測試（不需要 UE5）。警告開最嚴，並關閉 RTTI 與例外。
set -e
cd "$(dirname "$0")/.."
OUT="${TMPDIR:-/tmp}/skillcreator_terrain_impact_tests"
g++ -std=c++17 -Wall -Wextra -Wshadow -Wconversion -Wsign-conversion -Werror -fno-rtti -fno-exceptions \
    -IPublic Tests/terrain_impact_tests.cpp -o "$OUT"
"$OUT"
