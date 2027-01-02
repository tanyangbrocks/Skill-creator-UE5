# -*- coding: utf-8 -*-
"""
批量把使用者 Fab 庫的內容包安裝進「Editor 開著的那個專案」。預設只預演（dry-run），不下載任何東西。
**真的下載要加 --yes，而且只在使用者於聊天中明確同意「這份清單」之後才能加。**

  python -I scripts/fab_install.py <清單檔>                 # 預演：逐項列出會裝什麼、已裝過的跳過
  python -I scripts/fab_install.py <清單檔> --yes           # 真的安裝
  python -I scripts/fab_install.py <清單檔> --yes --delay 20 --limit 5

清單檔：每行一個 Fab 標題（與 Saved/fab-library-all.json 的 title 完全相同）或 listingId；空行與 # 開頭略過。
安裝格式：預設 unreal-engine（取 Fab 回報的最新可用版本）；可在行尾加 ` @@ fbx`、` @@ glb` 等指定其他格式。
行為：
 - 需要 Editor 帶 MCP 開著（scripts\\start-editor.ps1）並已登入 Fab；庫快照用 scripts\\fab_library.py dump 產生。
 - install_fab_listing 是「交出去就不管」：回 handed-to-editor 只代表下載開始；每項之間等 --delay 秒，避免一次塞爆。
 - 已安裝紀錄存在 Saved/fab-installed.json（以 listingId＋格式為鍵），重跑會跳過，避免重複匯入。
 - 回 choose-file、EULA 拒絕、未登入等非成功狀態：記下並繼續下一項（未登入與 EULA 直接停止，因為後面都會一樣失敗）。
 - 下載的內容只放本機專案的 Content\\，不進 git：安裝完成後執行 python -I scripts/fab_ignore_new.py，把 Fab 新增的資料夾寫進 .gitignore。
結果逐項寫到 Saved/fab-install-log.json；內容包會寫進 Editor 開著的專案的 Content\\。
"""
import json, sys, os, time, argparse
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import fab_library as F
for _s in (sys.stdout, sys.stderr):
    try: _s.reconfigure(encoding="utf-8")
    except Exception: pass

LIB = "Saved/fab-library-all.json"
STATE = "Saved/fab-installed.json"
LOG = "Saved/fab-install-log.json"
BEFORE = "Saved/fab-content-before.json"

def load_json(p, default):
    return json.load(open(p, encoding="utf-8")) if os.path.exists(p) else default

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("list"); ap.add_argument("--yes", action="store_true")
    ap.add_argument("--delay", type=float, default=15.0); ap.add_argument("--limit", type=int, default=0)
    x = ap.parse_args()
    lib = load_json(LIB, None)
    if not lib: sys.exit(f"找不到 {LIB}，先執行 python -I scripts/fab_library.py dump --out {LIB}")
    by_title = {i["title"]: i for i in lib["items"]}; by_id = {i["listingId"]: i for i in lib["items"]}
    state = load_json(STATE, {}); log = load_json(LOG, [])
    todo = []
    for ln in open(x.list, encoding="utf-8"):
        ln = ln.strip()
        if not ln or ln.startswith("#"): continue
        name, _, fmt = ln.partition(" @@ ")   # 標題本身可能含「|」，所以格式用 " @@ " 分隔
        name, fmt = name.strip(), fmt.strip()
        it = by_id.get(name) or by_title.get(name)
        fmt = fmt or "unreal-engine"
        if not it: print(f"✗ 找不到：{name}"); continue
        opts = [o for o in it.get("installOptions", []) if o["assetFormat"] == fmt]
        if not it.get("installable") or not opts: print(f"✗ 不可裝（{fmt}）：{it['title']}"); continue
        todo.append((it, opts[0]))
    print(f"清單 {len(todo)} 項可安裝；{'【真的安裝】' if x.yes else '【預演，不下載】'}")
    n = 0
    F.init()
    if x.yes and not os.path.exists(BEFORE):   # 安裝前快照 Content 第一層資料夾，之後 fab_ignore_new.py 用來找出 Fab 新增的
        json.dump(sorted(os.listdir("Content")) if os.path.isdir("Content") else [], open(BEFORE, "w", encoding="utf-8"), ensure_ascii=False)
    for it, o in todo:
        key = it["listingId"] + ":" + o["assetFormat"]
        tag = f"{it['title']}｜{it['seller']}｜{'/'.join(it.get('licenses', []))}｜{o['assetFormat']} {o.get('engineVersion','')} {o.get('distributionMethod','')}"
        if key in state: print("＝ 已裝過，跳過：" + tag); continue
        if not x.yes: print("○ 會安裝：" + tag); continue
        if x.limit and n >= x.limit: print("達到 --limit，停止"); break
        args = {"listingId": it["listingId"], "assetFormat": o["assetFormat"], "title": it["title"]}
        if o.get("engineVersion"): args["engineVersion"] = o["engineVersion"]
        if o.get("distributionMethod"): args["distributionMethod"] = o["distributionMethod"]
        try:
            res = F.unwrap(F.call("FabToolset.FabToolset.InstallFabListing", args))
        except Exception as e:
            res = {"status": "error", "message": str(e)[:300]}
        st = res.get("status") if isinstance(res, dict) else "?"
        msg = (res.get("message") if isinstance(res, dict) else str(res)) or ""
        print(f"{'✓' if st in ('handed-to-editor','already-in-progress') else '✗'} [{st}] {it['title']} {msg[:120]}")
        log.append({"time": time.strftime("%F %T"), "listingId": it["listingId"], "title": it["title"], "format": o["assetFormat"], "status": st, "message": msg[:300]})
        if st in ("handed-to-editor", "already-in-progress"):
            state[key] = {"title": it["title"], "time": time.strftime("%F %T"), "status": st}; n += 1
        json.dump(state, open(STATE, "w", encoding="utf-8"), ensure_ascii=False, indent=1)
        json.dump(log, open(LOG, "w", encoding="utf-8"), ensure_ascii=False, indent=1)
        low = msg.lower()
        if "sign" in low and "not" in low or "eula" in low or "agreement" in low:
            print("停止：未登入或需先接受授權協議（只能使用者自己處理）。"); break
        time.sleep(x.delay)
    print("完成。交出去的項目要到 Editor 的內容瀏覽器／Output Log 確認是否真的匯入。")

main()
