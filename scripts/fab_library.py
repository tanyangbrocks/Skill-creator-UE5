# -*- coding: utf-8 -*-
"""
把使用者的 Fab 庫整份抓到本機 JSON，之後用本機工具篩選，不必把大量結果塞進對話。
需要 Editor 帶 MCP 開著（scripts\\start-editor.ps1）且 Editor 內已登入 Fab。

  python -I scripts/fab_library.py dump  [--types vfx,3d-model] [--out Saved/fab-library.json]
  python -I scripts/fab_library.py find  <關鍵字> [--type vfx] [--json path]     # 查本機快取
  python -I scripts/fab_library.py raw   <Toolset.Tool> '<json 參數>'            # 直接呼叫任一 MCP 工具
"""
import json, sys, os, time, argparse, urllib.request
for _s in (sys.stdout, sys.stderr):
    try: _s.reconfigure(encoding="utf-8")
    except Exception: pass

URL = os.environ.get("UE_MCP_URL", "http://127.0.0.1:8000/mcp")
_sid = None
_id = 0

def _post(body, timeout=120):
    global _sid
    h = {"Content-Type": "application/json", "Accept": "application/json, text/event-stream"}
    if _sid: h["Mcp-Session-Id"] = _sid
    req = urllib.request.Request(URL, json.dumps(body).encode(), h)
    with urllib.request.urlopen(req, timeout=timeout) as r:
        _sid = r.headers.get("Mcp-Session-Id", _sid)
        raw = r.read().decode("utf-8")
        ct = r.headers.get("Content-Type", "")
    if "event-stream" in ct:
        for line in raw.splitlines():
            if line.startswith("data:"):
                try: return json.loads(line[5:].strip())
                except Exception: pass
        return None
    return json.loads(raw) if raw.strip() else None

def rpc(method, params=None):
    global _id
    _id += 1
    return _post({"jsonrpc": "2.0", "id": _id, "method": method, "params": params or {}})

def init():
    r = rpc("initialize", {"protocolVersion": "2025-06-18", "capabilities": {}, "clientInfo": {"name": "fab_library.py", "version": "1"}})
    _post({"jsonrpc": "2.0", "method": "notifications/initialized"})
    return r

def call(tool, args):
    r = rpc("tools/call", {"name": "call_tool", "arguments": {"toolset_name": tool.rsplit(".", 1)[0], "tool_name": tool, "arguments": args}})
    if r is None or "error" in r: raise RuntimeError(json.dumps(r, ensure_ascii=False)[:500])
    res = r["result"]
    # 若回的是任務而非結果，輪詢
    task = res.get("task") or (res.get("_meta") or {}).get("task")
    if task and not res.get("content"):
        tid = task.get("taskId") or task.get("id")
        for _ in range(120):
            time.sleep(1)
            g = rpc("tasks/result", {"taskId": tid})
            if g and "result" in g and g["result"].get("content"): res = g["result"]; break
    text = "".join(c.get("text", "") for c in res.get("content", []))
    if res.get("isError"): raise RuntimeError(text[:500])
    return text

def unwrap(text):
    d = json.loads(text)
    if isinstance(d, dict) and "returnValue" in d:
        try: return json.loads(d["returnValue"])
        except Exception: return d["returnValue"]
    return d

def dump(types, out):
    init()
    items, seen = [], set()
    for t in (types or [""]):
        cur = ""
        while True:
            a = {"count": 24, "sortBy": "newest", "cursor": cur}
            if t: a["listingTypes"] = t
            d = unwrap(call("FabToolset.FabToolset.SearchFabMyLibrary", a))
            for it in d.get("results", []):
                if it["listingId"] not in seen:
                    seen.add(it["listingId"]); items.append(it)
            cur = d.get("nextCursor") or ""
            print(f"[{t or 'all'}] 累計 {len(items)}", file=sys.stderr)
            if not cur: break
    os.makedirs(os.path.dirname(out) or ".", exist_ok=True)
    json.dump({"fetched": time.strftime("%Y-%m-%d %H:%M"), "count": len(items), "items": items}, open(out, "w", encoding="utf-8"), ensure_ascii=False, indent=1)
    print(f"已存 {len(items)} 筆 → {out}")

def find(kw, typ, path):
    d = json.load(open(path, encoding="utf-8"))
    kw = (kw or "").lower()
    for it in d["items"]:
        if typ and it.get("listingType") != typ: continue
        if kw and kw not in (it["title"] + " " + it.get("seller", "")).lower(): continue
        opts = ",".join(o["assetFormat"] + ("@" + o["engineVersion"].replace("UE_", "") if o.get("engineVersion") else "") for o in it.get("installOptions", [])) or ("不可裝：" + it.get("notInstallableReason", "")[:40])
        print(f"{it['title']} | {it.get('seller')} | {it.get('listingType')} | {'/'.join(it.get('licenses', []))} | {opts} | {it['listingId']}")

if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("cmd"); ap.add_argument("a", nargs="*")
    ap.add_argument("--types", default=""); ap.add_argument("--type", default="")
    ap.add_argument("--out", default="Saved/fab-library.json"); ap.add_argument("--json", default="Saved/fab-library.json")
    x = ap.parse_args()
    if x.cmd == "dump": dump([t for t in x.types.split(",") if t] or None, x.out)
    elif x.cmd == "find": find(x.a[0] if x.a else "", x.type, x.json)
    elif x.cmd == "raw":
        init(); print(call(x.a[0], json.loads(x.a[1]) if len(x.a) > 1 else {}))
