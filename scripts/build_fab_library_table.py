# -*- coding: utf-8 -*-
"""
產生「Fab 庫存表」：使用者 Fab 庫裡有哪些素材（可依類別、類型、狀態篩選）、哪些已下載到專案。
  python -I scripts/build_fab_library_table.py            # 先嘗試連 Editor 的 MCP 重抓庫（連不上就用 Saved/fab-library-all.json 的舊快照），再產生
  python -I scripts/build_fab_library_table.py --no-fetch # 只用現有快照
輸出：
  docs/素材記錄/fab-庫存.json   精簡資料（進 git；含「下載紀錄」，不會因為 Saved 被清掉而遺失）
  docs/素材記錄/fab-庫存.html   可搜尋、篩選的表（雙擊用瀏覽器開，資料內嵌）
  docs/素材記錄/index.html      「Fab 匯入」分頁的資料（// <<FAB>> 到 // <<FABEND>> 之間，只列已下載的）
分類：依類型＋標題關鍵字自動猜（RULES）；猜不到的放「其他」。要改某一項：寫進 docs/素材記錄/fab-分類覆寫.json（{"listingId 或標題": "類別"}）。
下載紀錄來源：Saved/fab-installed.json（scripts/fab_install.py 寫的）＋ Editor log 的 workflow completed；本機狀態以實際 Content 資料夾為準。
之後匯入更多模型進庫：重跑這支腳本即可（新項目會出現，已下載紀錄保留）。
"""
import json, os, re, sys, time, subprocess
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
for _s in (sys.stdout, sys.stderr):
    try: _s.reconfigure(encoding="utf-8")
    except Exception: pass

SNAP = "Saved/fab-library-all.json"
OUTJ = "docs/素材記錄/fab-庫存.json"
OUTH = "docs/素材記錄/fab-庫存.html"
OVR = "docs/素材記錄/fab-分類覆寫.json"
PROJECT = os.path.basename(os.getcwd())

RULES = {
 "3d-model": [
  ("角色與生物", r"character|girl|woman|women|female|male|\bman\b|soldier|monster|knight|vampire|dragon|animal|bird|canary|robin|paragon|assassin|trooper|pilot|metahuman|survival|guard|whisper|clown|minions|base mesh|creature|outfit|tactical"),
  ("服裝", r"t-?shirt|jacket|clothing|henley"),
  ("武器", r"weapon|sword|\bgun\b|mauser|mac-10|m1911|ammo|karabiner|melee"),
  ("載具", r"vehicle|\bcars?\b|truck|spaceship|ship"),
  ("植物", r"tree|megaplants|plant|foliage|shrub|forest|beech|bush|grass|flower|cypress|pine|willow|bamboo|biome|fern|lavender|heather|aspen|birch|oak|ash\b|maple|fir\b|spruce|cherry|poplar|cottonwood|reed|bulrush|knotweed|dandelion|elder|hazel|hornbeam|juniper|ginkgo|medlar|trunks?|sapling"),
  ("岩石與地形", r"rock|stone|terrain|landscape|mountain|cliff|pebble|quarry|lava|canal"),
  ("建築與場景", r"village|city|building|cabin|temple|ruins|medieval|environment|interior|room|saloon|\bmine\b|cave|station|corridor|hospital|street|bazaar|outpost|house|residential|library|coffee|casino|junkyard|power plant|sandbox|underground|world|cabins|trench|sci-fi"),
  ("家具與道具", r"furniture|chair|table|props?|tools|refrigerator|radio|dumpster|trash|gym|food|chess|claw|banner|banquet|potato|pack|moulding|turnstile|pork"),
 ],
 "vfx": [
  ("火焰", r"fire|flame|torch|candle|ember|burn"),
  ("風與氣流", r"wind|tornado|sandstorm|storm"),
  ("魔法與法術", r"magic|spell|orb|portal|circle|glyph|swirl|aura|arcane|niagara pack|free niagara|fx variety|mixed vfx"),
  ("斬擊／衝擊／拖尾", r"slash|impact|shockwave|trail|sword|melee|muzzle|spline|arrow|zoom|frames?"),
  ("爆炸", r"explosion|boom"),
  ("護盾／全息／領域", r"shield|dome|barrier|hologram|chain"),
  ("後製與畫面", r"post|blur|glitch|crt|censor|wipe|lens|distortion|jpeg|lines effect|scan|vortex|lightshaft|atmosphere"),
  ("水與氣泡", r"water|bubble|splash"),
  ("雷電", r"lightning|zap|electric"),
  ("血與生物", r"blood|tentacle|pee|poo"),
  ("煙霧／雲／VDB", r"smoke|cloud|fog|vdb|dust|vapor|floating island"),
  ("掉落／慶祝／金錢", r"loot|gift|money|flower|stars|collapse|destruction|invisible"),
 ],
 "material": [("地形材質", r"landscape|terrain|grass|lava|asphalt|pavement|surface|organic"), ("風格化／原型", r"stylize|grid|prototype|splash")],
}
TYPE_NAME = {"3d-model": "3D 模型", "vfx": "特效 VFX", "material": "材質", "ui": "介面 UI", "tool-and-plugin": "工具／外掛", "game-system": "遊戲系統", "audio": "音訊", "animation": "動畫", "decal": "貼花", "hdri": "HDRI", "brush": "筆刷", "sprites-and-flipbooks": "精靈／序列圖", "game-template": "遊戲範本", "tutorials-examples": "教學範例"}

def classify(it, ovr):
    for k in (it["listingId"], it["title"]):
        if k in ovr: return ovr[k]
    t = it["title"].lower()
    for name, pat in RULES.get(it["listingType"], []):
        if re.search(pat, t): return name
    return "其他"

def fetch():
    try:
        import fab_library as F
        F.dump([], SNAP)
        return True
    except Exception as e:
        print("連不上 Editor MCP，改用現有快照：", str(e)[:100]); return False

def main():
    if "--no-fetch" not in sys.argv: fetch()
    if not os.path.exists(SNAP): sys.exit("沒有快照 " + SNAP)
    snap = json.load(open(SNAP, encoding="utf-8"))
    ovr = json.load(open(OVR, encoding="utf-8")) if os.path.exists(OVR) else {}
    old = {i["id"]: i for i in json.load(open(OUTJ, encoding="utf-8"))["items"]} if os.path.exists(OUTJ) else {}
    state = json.load(open("Saved/fab-installed.json", encoding="utf-8")) if os.path.exists("Saved/fab-installed.json") else {}
    logp = "Saved/Logs/SkillCreatorUE5.log"
    done = set(re.findall(r"completed for asset ([0-9a-f-]{36})", open(logp, encoding="utf-8", errors="ignore").read())) if os.path.exists(logp) else set()
    items = []
    for it in snap["items"]:
        lid = it["listingId"]
        uo = [o for o in it.get("installOptions", []) if o["assetFormat"] == "unreal-engine"]
        ver = max([v.replace("UE_", "") for v in it.get("engineVersions", []) if v.startswith("UE_")] or [""], key=lambda s: [int(x) for x in re.findall(r"\d+", s)] or [0])
        dl = list(old.get(lid, {}).get("downloads", []))
        for k, v in state.items():
            if k.startswith(lid + ":") and lid in done and not any(d["project"] == PROJECT and d["format"] == k.split(":")[1] for d in dl):
                dl.append({"project": PROJECT, "format": k.split(":")[1], "date": v["time"][:10]})
        items.append({"id": lid, "title": it["title"], "seller": it.get("seller", ""), "type": it["listingType"], "typeName": TYPE_NAME.get(it["listingType"], it["listingType"]),
                      "cat": classify(it, ovr), "license": "/".join(l.get("name", "?") if isinstance(l, dict) else str(l) for l in it.get("licenses", [])),
                      "formats": it.get("assetFormats", []), "ue": ver, "ueOption": uo[0].get("engineVersion", "").replace("UE_", "") if uo else "",
                      "installable": bool(it.get("installable")), "why": (it.get("notInstallableReason") or "")[:80], "added": (it.get("addedAt") or "")[:10], "url": it.get("fabUrl", ""), "downloads": dl})
    items.sort(key=lambda x: (x["type"], x["cat"], x["title"].lower()))
    meta = {"fetched": snap.get("fetched", ""), "count": len(items), "note": "由 scripts/build_fab_library_table.py 產生；下載紀錄保留歷次結果。分類為標題關鍵字自動猜，可用 fab-分類覆寫.json 修正。"}
    json.dump({"meta": meta, "items": items}, open(OUTJ, "w", encoding="utf-8", newline="\n"), ensure_ascii=False, indent=1)
    write_html(meta, items)
    patch_index(items)
    n_dl = sum(1 for i in items if i["downloads"])
    print(f"庫 {len(items)} 筆；已下載過 {n_dl} 筆；類型：", {k: sum(1 for i in items if i['typeName'] == k) for k in sorted({i['typeName'] for i in items})})

def write_html(meta, items):
    data = json.dumps(items, ensure_ascii=False)
    html = """<!DOCTYPE html><html lang="zh-Hant"><head><meta charset="utf-8"><title>Fab 庫存表</title>
<style>body{font:14px system-ui,"Microsoft JhengHei",sans-serif;margin:16px;color:#222}h1{font-size:18px}input,select{padding:5px;margin:0 6px 6px 0}
table{border-collapse:collapse;width:100%}th,td{border-bottom:1px solid #ddd;padding:4px 6px;text-align:left;vertical-align:top}th{position:sticky;top:0;background:#f4f4f4;cursor:pointer}
.tag{font-size:12px;padding:1px 6px;border-radius:8px;background:#eef}.ok{background:#dfd}.no{background:#fdd}.note{color:#666}a{color:#06c}</style></head><body>
<h1>Fab 庫存表</h1><p class="note">__META__｜資料內嵌；更新請重跑 <code>python -I scripts/build_fab_library_table.py</code>。「已下載」＝該專案資料夾曾從 Fab 安裝過（素材本體不進 git）。</p>
<div><input id="q" placeholder="搜尋標題／賣家"><select id="type"></select><select id="cat"></select><select id="st"><option value="">全部狀態</option><option value="dl">已下載</option><option value="nodl">未下載且可裝</option><option value="no">不可裝</option></select>
<select id="ver"><option value="">全部版本</option><option value="5.9">可裝 5.9</option></select></div><p id="cnt" class="note"></p>
<table><thead><tr><th data-k="title">名稱</th><th data-k="typeName">類型</th><th data-k="cat">類別</th><th data-k="seller">賣家</th><th data-k="license">授權</th><th data-k="ueOption">可裝版本</th><th>狀態</th><th>連結</th></tr></thead><tbody id="b"></tbody></table>
<script>const D=__DATA__;let sk="title",sd=1;const $=s=>document.querySelector(s);
const uniq=(k)=>[...new Set(D.map(x=>x[k]))].sort();
function fill(id,k,all){$(id).innerHTML='<option value="">'+all+'</option>'+uniq(k).map(v=>`<option>${v}</option>`).join("")}
fill("#type","typeName","全部類型");fill("#cat","cat","全部類別");
function esc(s){return String(s).replace(/[&<>"]/g,c=>({"&":"&amp;","<":"&lt;",">":"&gt;",'"':"&quot;"}[c]))}
function render(){const q=$("#q").value.toLowerCase(),t=$("#type").value,c=$("#cat").value,st=$("#st").value,v=$("#ver").value;
let f=D.filter(x=>(!q||(x.title+" "+x.seller).toLowerCase().includes(q))&&(!t||x.typeName==t)&&(!c||x.cat==c)&&(st!="dl"||x.downloads.length)&&(st!="nodl"||(!x.downloads.length&&x.installable))&&(st!="no"||!x.installable)&&(!v||x.ueOption==v));
f.sort((a,b)=>String(a[sk]).localeCompare(String(b[sk]),"zh")*sd);
$("#cnt").textContent=`顯示 ${f.length} ／ ${D.length}；已下載 ${D.filter(x=>x.downloads.length).length}`;
$("#b").innerHTML=f.map(x=>`<tr><td>${esc(x.title)}</td><td>${esc(x.typeName)}</td><td>${esc(x.cat)}</td><td>${esc(x.seller)}</td><td>${esc(x.license)}</td><td>${esc(x.ueOption||(x.installable?"非 UE 格式":""))}</td><td>${x.downloads.length?'<span class="tag ok">已下載 '+esc(x.downloads.map(d=>d.project+" "+d.date).join("、"))+'</span>':(x.installable?'<span class="tag">未下載</span>':'<span class="tag no" title="'+esc(x.why)+'">不可裝</span>')}</td><td><a href="${esc(x.url)}" target="_blank" rel="noopener">Fab</a></td></tr>`).join("")}
["#q","#type","#cat","#st","#ver"].forEach(s=>$(s).oninput=render);
document.querySelectorAll("th[data-k]").forEach(h=>h.onclick=()=>{const k=h.dataset.k;sd=(sk==k)?-sd:1;sk=k;render()});render();</script></body></html>"""
    html = html.replace("__DATA__", data.replace("</", "<\\/")).replace("__META__", f"快照 {meta['fetched']}，共 {meta['count']} 筆")
    open(OUTH, "w", encoding="utf-8", newline="\n").write(html)

def patch_index(items):
    p = "docs/素材記錄/index.html"
    s = open(p, encoding="utf-8").read()
    rows = [[i["title"], i["seller"], i["typeName"] + "／" + i["cat"], i["license"], (i["ueOption"] or "-"), "、".join(d["project"] + " " + d["date"] for d in i["downloads"]), i["url"]] for i in items if i["downloads"]]
    block = "// <<FAB>>\nconst FAB = " + json.dumps(rows, ensure_ascii=False) + ";\n// <<FABEND>>"
    if "// <<FAB>>" in s:
        s = re.sub(r"// <<FAB>>.*?// <<FABEND>>", lambda m: block, s, flags=re.S)
    else:
        s = s.replace("const AUDIO = [", block + "\nconst AUDIO = [", 1)
        s = s.replace('["audio","音訊（" + AUDIO.length + "）"],', '["audio","音訊（" + AUDIO.length + "）"],["fab","Fab 匯入（" + FAB.length + "）"],', 1)
        s = s.replace("function packagesTab(){", '''function fabTab(){
  const f = FAB.filter(r => !q || r.join(" ").toLowerCase().includes(q));
  return `<h2>Fab 匯入</h2><p class="note">從使用者 Fab 庫下載進專案的內容包（來源類型＝外部匯入；素材本體只在本機 <code>Content/</code>，被 .gitignore 擋掉，不進 git）。完整庫存（含未下載）見 <code>docs/素材記錄/fab-庫存.html</code>，由 <code>scripts/build_fab_library_table.py</code> 產生；本分頁由同一支腳本改寫，不要手改。授權欄為 Fab 標示，細節以各頁面為準（CC BY 需標示作者）。</p>
  <div class="card"><div class="tools"><input id="q" placeholder="搜尋" value="${esc(q)}"></div><p class="note">顯示 ${f.length} ／ ${FAB.length} 列。</p>
  <div class="scroll"><table><thead><tr><th>名稱</th><th>作者</th><th>類別</th><th>授權</th><th>UE 版本</th><th>下載（專案 日期）</th><th>來源網址</th></tr></thead><tbody>` +
  f.map(r => "<tr>" + r.slice(0, 6).map(c => `<td>${esc(c)}</td>`).join("") + `<td><a href="${esc(r[6])}" target="_blank" rel="noopener">Fab</a></td></tr>`).join("") + `</tbody></table></div></div>`;
}
function packagesTab(){''', 1)
        s = s.replace('else if (tab === "audio") h = audioTab();', 'else if (tab === "audio") h = audioTab();\n  else if (tab === "fab") h = fabTab();', 1)
    open(p, "w", encoding="utf-8", newline="\n").write(s)

main()
