#!/bin/sh
# 用 g++ 編譯並執行 SkillEditorUI 規則層測試（不需要 UE5）。
# 警告開到最嚴（含 -Wshadow／-Wconversion），並關閉 RTTI 與例外，與 UE5 的編譯設定一致。
set -e
cd "$(dirname "$0")/.."
M=Source/SkillEditorUI/Private/Model
OUT="${TMPDIR:-/tmp}/skillediorui_model_tests"
g++ -std=c++17 -Wall -Wextra -Wshadow -Wconversion -Wsign-conversion -Wold-style-cast -Werror -fno-rtti -fno-exceptions \
    Tests/main.cpp $M/SkEdExpr.cpp $M/SkEdGraph.cpp $M/SkEdLayout.cpp $M/SkEdJson.cpp $M/SkEdLayoutDoc.cpp $M/SkEdOps.cpp $M/SkEdValidate.cpp $M/SkEdView.cpp $M/SkEdAnim.cpp $M/SkEdExprEdit.cpp $M/SkEdRunes.cpp $M/SkEdViewTests.cpp $M/SkEdOpsTests.cpp $M/SkEdModelTests.cpp -o "$OUT"
"$OUT"
