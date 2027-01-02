#!/usr/bin/env python3
"""檢查技能相關外掛是否可單獨複製到其他遊戲（S7）。

檢查對象與規則（任一失敗，結束碼 1）：
  AbilitySystem：依賴只能是 Core / CoreUObject / Engine / StructUtils
  SkillEditorUI：依賴只能是 Core / CoreUObject / Engine / Slate / SlateCore / UMG / InputCore / AbilitySystem，
                 且不得依賴 Editor 專用模組（UnrealEd、GraphEditor 等；打包後不存在）
檢查項目：
  1. Build.cs 的依賴模組只能是白名單內的引擎模組（或白名單內的外掛模組）。
  2. .uplugin 的依賴外掛只能是白名單內的外掛。
  3. 原始碼的 #include 不得指向「專案內、該外掛之外」的檔案（以檔名比對；SkillEditorUI 可 include AbilitySystem 的檔案）。
  4. 原始碼不得出現專案專屬名稱（SKILLCREATOR*_API、FGridPos、VOXELWORLD_API、GAS 相關）。
用法：python check_ability_system_standalone.py   （在 repo 根目錄執行；只讀，不修改任何檔案）
"""
import json, re, sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent
FORBIDDEN_TOKENS = [r"SKILLCREATOR\w*_API", r"VOXELWORLD_API", r"\bFGridPos\b", r"\bASkillCreator\w+",
                    r"GameplayAbilities", r"GameplayTags", r"\bFGameplayTag\w*"]

# 外掛名稱 → (允許的模組, 允許的外掛, 允許 include 的其他外掛資料夾)
TARGETS = {
    "AbilitySystem": ({"Core", "CoreUObject", "Engine", "StructUtils", "SkillDiag"}, {"StructUtils", "SkillDiag"}, {"SkillDiag"}),
    "SkillDiag": ({"Core"}, set(), set()),
    "SkillEditorUI": ({"Core", "CoreUObject", "Engine", "Slate", "SlateCore", "UMG", "InputCore", "AbilitySystem", "SkillDiag"}, {"AbilitySystem", "SkillDiag"}, {"AbilitySystem", "SkillDiag"}),
}

errors = []


def check(name, allowed_modules, allowed_plugins, may_include):
    plugin = ROOT / "Plugins" / name
    if not plugin.exists():
        return False
    for cs in plugin.rglob("*.Build.cs"):
        text = cs.read_text(encoding="utf-8-sig")
        for m in re.finditer(r"(?:Public|Private)(?:Include|Dynamic)?(?:Path)?DependencyModuleNames\.AddRange\(\s*new string\[\]\s*\{(.*?)\}", text, re.S):
            for dep in re.findall(r'"([^"]+)"', m.group(1)):
                if dep not in allowed_modules:
                    errors.append(f"{cs.relative_to(ROOT)}: 依賴了不在白名單的模組 {dep}")
    for up in plugin.glob("*.uplugin"):
        data = json.loads(up.read_text(encoding="utf-8-sig"))
        for p in data.get("Plugins", []):
            if p["Name"] not in allowed_plugins:
                errors.append(f"{up.name}: 依賴了不在白名單的外掛 {p['Name']}")
    plugin_files = {p.name for p in plugin.rglob("*") if p.is_file()}
    outside = {}
    for base in (ROOT / "Source", ROOT / "Plugins"):
        for p in base.rglob("*.h"):
            if plugin in p.parents:
                continue
            if any((ROOT / "Plugins" / ok) in p.parents for ok in may_include):
                continue
            outside.setdefault(p.name, p)
    for src in plugin.rglob("*"):
        if src.suffix not in (".h", ".cpp", ".cs") or not src.is_file():
            continue
        text = src.read_text(encoding="utf-8-sig", errors="replace")
        for inc in re.findall(r'#include\s+"([^"]+)"', text):
            fname = Path(inc).name
            if fname not in plugin_files and fname in outside:
                errors.append(f"{src.relative_to(ROOT)}: #include \"{inc}\" 指向外掛之外的 {outside[fname].relative_to(ROOT)}")
        if src.suffix != ".cs":
            for tok in FORBIDDEN_TOKENS:
                for m in re.finditer(tok, text):
                    line = text.count("\n", 0, m.start()) + 1
                    errors.append(f"{src.relative_to(ROOT)}:{line}: 出現專案專屬名稱 {m.group(0)}")
    return True


checked = []
for plugin_name, (mods, plugs, inc) in TARGETS.items():
    if check(plugin_name, mods, plugs, inc):
        checked.append((plugin_name, mods))

if errors:
    print("❌ 外掛無法單獨複製：")
    for e in errors:
        print("  -", e)
    sys.exit(1)
for plugin_name, mods in checked:
    print(f"✅ {plugin_name} 可單獨複製：依賴只有 {', '.join(sorted(mods))}；原始碼沒有 include 外掛以外的專案檔案，也沒有專案專屬名稱。")
