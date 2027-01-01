#!/bin/sh
# 用 g++ 編譯並執行「符文」規則層測試（不需要 UE5；docs/plan-技能符文.md R5、R7）。
set -e
cd "$(dirname "$0")/.."
M=Source/SkillEditorUI/Private/Model
OUT="${TMPDIR:-/tmp}/skillediorui_rune_tests"
g++ -std=c++17 -Wall -Wextra -Wshadow -Wconversion -Wsign-conversion -Wold-style-cast -Werror -fno-rtti -fno-exceptions \
    -I$M Tests/rune_tests.cpp $M/SkEdExpr.cpp $M/SkEdRunes.cpp $M/SkEdExprEdit.cpp -o "$OUT"
"$OUT"
