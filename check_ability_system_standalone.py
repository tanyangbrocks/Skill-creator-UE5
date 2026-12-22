#!/usr/bin/env python3
"""檢查 Plugins/AbilitySystem 是否可單獨複製到其他遊戲（S7）。

檢查項目（任一失敗，結束碼 1）：
  1. Build.cs 的依賴模組只能是白名單內的引擎模組。
  2. .uplugin 的依賴外掛只能是白名單內的外掛。
  3. 原始碼的 #include 不得指向「專案內、AbilitySystem 外」的檔案（以檔名比對）。
  4. 原始碼不得出現專案專屬名稱（SKILLCREATOR*_API、FGridPos、VOXELWORLD_API、GAS 相關）。
用法：python check_ability_system_standalone.py   （在 repo 根目錄執行；只讀，不修改任何檔案）
"""
import json, re, sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent
PLUGIN = ROOT / "Plugins" / "AbilitySystem"
ALLOWED_MODULES = {"Core", "CoreUObject", "Engine", "StructUtils"}
ALLOWED_PLUGINS = {"StructUtils"}
FORBIDDEN_TOKENS = [r"SKILLCREATOR\w*_API", r"VOXELWORLD_API", r"\bFGridPos\b", r"\bASkillCreator\w+",
                    r"GameplayAbilities", r"GameplayTags", r"\bFGameplayTag\w*"]

errors = []

# 1. Build.cs
for cs in PLUGIN.rglob("*.Build.cs"):
    text = cs.read_text(encoding="utf-8-sig")
    for m in re.finditer(r"(?:Public|Private)(?:Include|Dynamic)?(?:Path)?DependencyModuleNames\.AddRange\(\s*new string\[\]\s*\{(.*?)\}", text, re.S):
        for name in re.findall(r'"([^"]+)"', m.group(1)):
            if name not in ALLOWED_MODULES:
                errors.append(f"{cs.relative_to(ROOT)}: 依賴了不在白名單的模組 {name}")

# 2. .uplugin
for up in PLUGIN.glob("*.uplugin"):
    data = json.loads(up.read_text(encoding="utf-8-sig"))
    for p in data.get("Plugins", []):
        if p["Name"] not in ALLOWED_PLUGINS:
            errors.append(f"{up.name}: 依賴了不在白名單的外掛 {p['Name']}")

# 3 & 4. 原始碼
plugin_files = {p.name for p in PLUGIN.rglob("*") if p.is_file()}
outside = {}
for base in (ROOT / "Source", ROOT / "Plugins"):
    for p in base.rglob("*.h"):
        if PLUGIN in p.parents:
            continue
        outside.setdefault(p.name, p)
for src in PLUGIN.rglob("*"):
    if src.suffix not in (".h", ".cpp", ".cs") or not src.is_file():
        continue
    text = src.read_text(encoding="utf-8-sig", errors="replace")
    for inc in re.findall(r'#include\s+"([^"]+)"', text):
        name = Path(inc).name
        if name not in plugin_files and name in outside:
            errors.append(f"{src.relative_to(ROOT)}: #include \"{inc}\" 指向外掛之外的 {outside[name].relative_to(ROOT)}")
    if src.suffix != ".cs":
        for tok in FORBIDDEN_TOKENS:
            for m in re.finditer(tok, text):
                line = text.count("\n", 0, m.start()) + 1
                errors.append(f"{src.relative_to(ROOT)}:{line}: 出現專案專屬名稱 {m.group(0)}")

if errors:
    print("❌ AbilitySystem 無法單獨複製：")
    for e in errors:
        print("  -", e)
    sys.exit(1)
print("✅ AbilitySystem 可單獨複製：依賴只有", ", ".join(sorted(ALLOWED_MODULES)),
      "；原始碼沒有 include 外掛以外的專案檔案，也沒有專案專屬名稱。")
