#!/bin/sh
# 用 g++ 編譯並執行天氣模型測試（不需要 UE5）。警告開最嚴，並關閉 RTTI 與例外。
set -e
cd "$(dirname "$0")/.."
OUT="${TMPDIR:-/tmp}/skillcreator_weather_tests"
g++ -std=c++17 -Wall -Wextra -Wshadow -Wconversion -Wsign-conversion -Wold-style-cast -Werror -fno-rtti -fno-exceptions \
    -IPublic Tests/weather_tests.cpp -o "$OUT"
"$OUT"
