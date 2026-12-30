"""素材記錄同步檢查：commit 前執行（python -I scripts/check_asset_records.py）。

檢查暫存區（git diff --cached）：只要動到素材，就必須同時動到對應的記錄檔，否則回傳 1。
  素材路徑：Content/UI、Content/Items、Content/Icons、Content/Data/DA_GameAssetRegistry、
            asset/inbox/gpt、asset/icons、asset/skill-editor-icons、asset/3d
  一律要有：docs/素材記錄/index.html
  動到 asset/inbox/gpt 或 Content/UI：還要有 docs/紀錄-介面素材製作過程.md
  動到 asset/inbox/gpt：還要有 asset/inbox/gpt/QUEUE.md 與 docs/清單-給GPT待做素材.md
只檢查「有沒有一起改」，不檢查內容對不對；內容要自己填。
"""
import subprocess, sys

ASSET = ("Content/UI/", "Content/Items/", "Content/Icons/", "Content/Data/DA_GameAssetRegistry",
         "asset/inbox/gpt/", "asset/icons/", "asset/skill-editor-icons/", "asset/3d/")
LOG = "docs/紀錄-介面素材製作過程.md"
TABLE = "docs/素材記錄/index.html"
QUEUE = "asset/inbox/gpt/QUEUE.md"
TODO = "docs/清單-給GPT待做素材.md"

out = subprocess.run(["git", "-c", "core.quotepath=off", "diff", "--cached", "--name-only"],
                     capture_output=True, text=True, encoding="utf-8").stdout.split("\n")
staged = {f.strip() for f in out if f.strip()}
hit = lambda pre: [f for f in staged if f.startswith(pre)]

need = set()
if any(hit(p) for p in ASSET):
    need.add(TABLE)
if hit("asset/inbox/gpt/") or hit("Content/UI/"):
    need.add(LOG)
if hit("asset/inbox/gpt/"):
    need |= {QUEUE, TODO}

missing = sorted(need - staged)
if missing:
    print("素材有變動，但下列記錄檔沒有一起 commit：")
    for m in missing:
        print("  -", m)
    print("請補記後 git add，或在回報裡說明為何不用補。")
    sys.exit(1)
print("素材記錄同步檢查通過" if need else "本次沒有素材變動")
