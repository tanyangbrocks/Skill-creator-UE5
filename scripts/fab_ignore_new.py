# -*- coding: utf-8 -*-
"""
Fab 安裝後，把「Content 第一層新增且未被 git 追蹤」的資料夾寫進 .gitignore（標記區塊），讓下載的素材只留在本機、不進 git。
比對基準是 fab_install.py 第一次 --yes 時存的 Saved/fab-content-before.json（安裝前的 Content 第一層資料夾）。
  python -I scripts/fab_ignore_new.py          # 預演：只列出會加哪些
  python -I scripts/fab_ignore_new.py --apply  # 寫入 .gitignore
git 只放說明文件與腳本；素材來源、作者、授權記在素材記錄表，不靠 git 存素材本體。
"""
import json, os, subprocess, sys
for _s in (sys.stdout, sys.stderr):
    try: _s.reconfigure(encoding="utf-8")
    except Exception: pass
BEGIN, END = "# >>> Fab 下載（fab_ignore_new.py 自動維護）", "# <<< Fab 下載"
before = set(json.load(open("Saved/fab-content-before.json", encoding="utf-8"))) if os.path.exists("Saved/fab-content-before.json") else None
if before is None: sys.exit("沒有安裝前快照 Saved/fab-content-before.json（fab_install.py 尚未 --yes 跑過）。")
tracked = set(l.split("/")[1] for l in subprocess.run(["git", "ls-files", "Content"], capture_output=True, text=True, encoding="utf-8").stdout.splitlines() if l.count("/") >= 2)
new = sorted(d for d in os.listdir("Content") if os.path.isdir("Content/" + d) and d not in before and d not in tracked)
gi = open(".gitignore", encoding="utf-8").read() if os.path.exists(".gitignore") else ""
cur = set()
if BEGIN in gi:
    blk = gi.split(BEGIN)[1].split(END)[0]
    cur = set(l.strip() for l in blk.splitlines() if l.strip())
want = sorted(cur | set(f"Content/{d}/" for d in new))
print("會忽略：", *want, sep="\n  ")
if "--apply" in sys.argv:
    base = gi.split(BEGIN)[0].rstrip("\n") + "\n" if BEGIN in gi else gi.rstrip("\n") + "\n"
    open(".gitignore", "w", encoding="utf-8", newline="\n").write(base + BEGIN + "\n" + "\n".join(want) + "\n" + END + "\n")
    print("已寫入 .gitignore")
