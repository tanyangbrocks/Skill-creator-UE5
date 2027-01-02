# -*- coding: utf-8 -*-
"""
針對特效素材表「庫內候選沒覆蓋到或只有舊版」的情境，唯讀搜尋 Fab 上架的免費特效（search_fab_listings），
扣掉使用者庫裡已有的，輸出 docs/評估-Fab上架候選特效（未持有）.md。不下載、不購買。
需要 Editor 帶 MCP 開著；庫快照用 scripts/fab_library.py dump 產生。
  python -I scripts/fab_search_gaps.py
"""
import json, sys, os, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import fab_library as F
for _s in (sys.stdout, sys.stderr):
    try: _s.reconfigure(encoding="utf-8")
    except Exception: pass

# (情境標籤, 對應特效 Id, 搜尋關鍵字)
Q = [
 ("傳送陣／領域／召喚陣", "teleport,domain,summon,cast_windup", ["magic circle", "summoning circle", "teleport portal", "rune circle"]),
 ("異常狀態：燃燒／凍結／中毒／麻痺／暈眩", "status_abnormal", ["freeze ice", "poison", "status effect", "stun", "burning"]),
 ("元素：冰", "elem_*", ["ice", "frost", "snow"]),
 ("元素：水", "elem_*", ["water splash", "water"]),
 ("元素：雷", "elem_*", ["lightning", "electric"]),
 ("元素：暗／光／毒", "elem_*", ["dark magic", "holy light", "toxic"]),
 ("血／受擊", "hit_spark,status_abnormal", ["blood", "hit impact", "slash impact"]),
 ("死亡／消散", "death_fade", ["dissolve", "disintegrate", "soul"]),
 ("升級／獲得／完成", "level_up,skill_learned,quest_done", ["level up", "power up", "heal", "buff", "sparkle"]),
 ("護盾／無敵／增益光環", "guard_shield,buff_*", ["shield", "aura", "barrier"]),
 ("衝擊波／爆炸", "boom_*,impact_*", ["explosion", "shockwave", "impact"]),
 ("塵土／落地／滑鏟", "land_dust,slide_dust", ["dust", "footstep", "ground impact"]),
 ("殘影／速度線／拖尾", "roll_afterimage,backdash,sprint_trail", ["afterimage", "speed lines", "trail", "dash"]),
 ("環境：火焰蔓延／煙／水花／碎屑", "world_particles,terrain_chunk_smoke", ["smoke", "debris", "splash", "fire spread"]),
 ("後製：狂暴／崩潰／驚慌", "emo_*", ["post process", "screen effect", "damage vignette"]),
]

PAID = '--paid' in sys.argv      # 加 --paid：改搜付費（依評分排序，每類取前 5 個並查價格）
PAGES = 1 if PAID else 4
FREE = not PAID
OUT = 'docs/評估-Fab上架候選特效（未持有，付費）.md' if PAID else 'docs/評估-Fab上架候選特效（未持有）.md'

def main():
    F.init()
    lib = json.load(open("Saved/fab-library-all.json", encoding="utf-8"))["items"]
    owned = {i["listingId"] for i in lib}
    out = ["# 評估：Fab 上架、但你庫裡還沒有的候選特效（免費）", "",
           f"產生：`scripts/fab_search_gaps.py`（{time.strftime('%F')}）。唯讀搜尋 `search_fab_listings`（{'付費，依評分排序，每類前 5 個，價格取自 get_fab_listing_details' if PAID else '只列免費'}、類型 vfx、格式 unreal-engine），已排除庫裡已有的。**只憑標題判斷，沒開過內容；沒下載、沒購買。** 免費清單可直接安裝（不必先加進庫），版本欄為 Fab 標示的引擎版本。", ""]
    seen = set()
    for label, ids, kws in Q:
        rows = []
        for kw in kws:
            cur = ""
            for page in range(PAGES):
                try:
                    d = F.unwrap(F.call("FabToolset.FabToolset.SearchFabListings", {"keywords": kw, "bFreeOnly": FREE, "listingTypes": "vfx", "assetFormats": "unreal-engine", "count": 24, "sortBy": "rating", "cursor": cur}))
                except Exception as e:
                    print("失敗", kw, str(e)[:120]); break
                for it in d.get("results", []):
                    if it["listingId"] in owned or it["listingId"] in seen: continue
                    seen.add(it["listingId"]); rows.append((kw, it))
                cur = d.get("nextCursor") or ""
                if not cur: break
        if PAID:
            rows = rows[:5]
        out += [f"## {label}（對應 `{ids}`）", ""]
        if not rows: out += ["- 沒有新的免費候選", ""]
        for kw, it in rows:
            v = [x for x in it.get("engineVersions", []) if x.startswith("UE_5")]
            has59 = "UE_5.9" in it.get("engineVersions", [])
            opt = [o for o in it.get("installOptions", []) if o["assetFormat"] == "unreal-engine"]
            can = f"可裝 {opt[0].get('engineVersion','').replace('UE_','')}" if opt else "不可裝"
            rating = it.get("rating")
            price = ""
            if PAID:
                try:
                    dd = F.unwrap(F.call("FabToolset.FabToolset.GetFabListingDetails", {"listingId": it["listingId"]}))
                    price = "｜價格 " + json.dumps([ (l.get('name'), l.get('price')) for l in dd.get('licenses', []) if isinstance(l, dict)], ensure_ascii=False)
                except Exception as e:
                    price = "｜價格查不到"
            out.append(f"- {it['title']}｜{it['seller']}｜{'/'.join(l.get('name', '?') if isinstance(l, dict) else str(l) for l in it.get('licenses', []))}｜{'標示支援 5.9' if has59 else '最新 ' + (v[-1].replace('UE_','') if v else '?')}｜{can}｜評分 {rating if rating else '無'}｜搜「{kw}」{price}｜{it.get('fabUrl','')}")
        out.append("")
        print(label, len(rows))
    open(OUT, "w", encoding="utf-8", newline="\n").write("\n".join(out) + "\n")
    print("共", len(seen), "個新候選")
main()
