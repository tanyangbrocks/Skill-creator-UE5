"""把 action_map.py 的對照表落實：挑檔、複製進專案、產生動作素材紀錄與登記表。
用法（電腦端，python -I）：
  python -I scripts/anim/sync_mixamo_actions.py --lib <Mixamo\\animations 資料夾> [--probe probe.json] [--write-probe-list list.json] [--apply]
    預設只預覽：印出缺少的動作名、各狀態數量、要複製幾個檔。
    --write-probe-list  把所有候選檔（每個動作名的全部變體）寫成清單，給 probe_mixamo_clips.py 量「原地／位移」
    --probe             讀量測結果；同名有多個變體時，優先挑原地的（位移交給程式，動畫要原地）
    --apply             複製進 asset/3d/action/mixamo/<群組>/<動作名>.fbx（已存在就跳過，不覆蓋），
                        寫 docs/素材記錄/動作素材紀錄.json 與 docs/動作/動作素材登記表.md
不刪除、不覆蓋任何檔案。來源 FBX 是外部下載內容，只讀取與複製，不執行。
"""
import os, re, sys, json, shutil, hashlib, datetime, collections

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from action_map import G   # noqa: E402

ROOT = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
DEST = os.path.join(ROOT, "asset", "3d", "action", "mixamo")
REC = os.path.join(ROOT, "docs", "素材記錄", "動作素材紀錄.json")
REG_MD = os.path.join(ROOT, "docs", "動作", "動作素材登記表.md")
HASH = re.compile(r"__([0-9a-f]{8})$")
STATUS = {"ok": "可直接接", "borrow": "借用相近動作", "gap": "庫裡沒有"}
WIRE = {"abp": "動畫藍圖", "action": "動作系統（PlayAction）", "npc": "NPC", "mob": "生物", "emote": "表情", "future": "之後才用"}


def arg(flag):
    return sys.argv[sys.argv.index(flag) + 1] if flag in sys.argv else None


def anim_key(name):
    s = re.sub(r"[^A-Za-z0-9 ]", " ", name)
    return "".join(w[:1].upper() + w[1:] for w in s.split())


def safe(name):
    return re.sub(r'[\\/:*?"<>|,]', "", name).strip()


def sha(p):
    h = hashlib.sha256()
    with open(p, "rb") as f:
        for b in iter(lambda: f.read(1 << 20), b""):
            h.update(b)
    return h.hexdigest()


def main():
    lib = arg("--lib")
    if not lib:
        raise SystemExit(__doc__)
    idx = collections.defaultdict(list)   # 動作名 → [(雜湊, 檔名)]
    for f in sorted(os.listdir(lib)):
        stem, ext = os.path.splitext(f)
        m = HASH.search(stem)
        if ext.lower() == ".fbx" and m:
            idx[HASH.sub("", stem)].append((m.group(1), f))
    probe = json.load(open(arg("--probe"), encoding="utf-8")) if arg("--probe") else {}

    used = collections.OrderedDict()   # 動作名 → {slots, group}
    missing = []
    for gid, gdesc, slots in G:
        for s in slots:
            for c in s["clips"]:
                if c not in idx:
                    missing.append((s["id"], c))
                    continue
                e = used.setdefault(c, {"slots": [], "group": gid})
                e["slots"].append(s["id"])
    print("槽位 %d 個；用到的動作 %d 種；庫裡找不到 %d 個" % (sum(len(s) for _, _, s in G), len(used), len(missing)))
    for sid, c in missing:
        print("  找不到：%s（%s）" % (c, sid))
    st = collections.Counter(s["status"] for _, _, sl in G for s in sl)
    print("槽位狀態：", {STATUS[k]: v for k, v in st.items()})

    if arg("--write-probe-list"):
        lst = {f: os.path.join(lib, f) for c in used for _, f in idx[c]}
        json.dump(lst, open(arg("--write-probe-list"), "w", encoding="utf-8"), ensure_ascii=False, indent=0)
        print("候選檔 %d 個，已寫入 %s" % (len(lst), arg("--write-probe-list")))

    def pick(c):
        vs = idx[c]
        def key(v):
            p = probe.get(v[1], {})
            if "error" in p:
                return (2, 9e9)
            return (0 if p.get("in_place") else 1, p.get("hip_travel_m", 9e9))
        return sorted(vs, key=lambda v: (key(v), v[0]))[0]

    clips = []
    for c, e in used.items():
        h, f = pick(c)
        clips.append((c, e, h, f))
    if "--apply" not in sys.argv:
        print("\n（預覽）會複製 %d 個檔到 %s；加 --apply 才動手" % (len(clips), DEST))
        return

    records, copied, skipped = [], 0, 0
    for c, e, h, f in clips:
        folder = os.path.join(DEST, e["group"])
        os.makedirs(folder, exist_ok=True)
        dst = os.path.join(folder, safe(c) + ".fbx")
        src = os.path.join(lib, f)
        if os.path.exists(dst):
            skipped += 1
        else:
            shutil.copy2(src, dst)
            copied += 1
        p = probe.get(f, {})
        records.append({
            "name": c, "anim_key": anim_key(c), "file": os.path.relpath(dst, ROOT).replace("\\", "/"),
            "sha256": sha(dst), "chosen_hash": h,
            "variants": [{"hash": vh, "file": vf, "in_place": probe.get(vf, {}).get("in_place"),
                          "hip_travel_m": probe.get(vf, {}).get("hip_travel_m")} for vh, vf in idx[c]],
            "probe": {k: p[k] for k in ("fps", "frames", "seconds", "bone_prefix", "bones", "has_mesh", "hip_travel_m", "in_place") if k in p},
            "used_by": sorted(set(e["slots"])),
            "downloaded": datetime.datetime.fromtimestamp(os.path.getmtime(src)).strftime("%Y-%m-%d"),
            "source": "Mixamo（Adobe）https://www.mixamo.com",
            "source_type": "外部匯入",
            "license": "使用者查過：免費、可商用，不要單獨把模型拿去賣（2026-12-31 使用者自述；條文連結待補）",
            "in_ue": False,
        })
    json.dump({"_說明": "由 scripts/anim/sync_mixamo_actions.py 產生；不要手改。in_ue 要等 import_generated_anims／匯入腳本真的匯入後才改 true。",
               "count": len(records), "clips": records}, open(REC, "w", encoding="utf-8"), ensure_ascii=False, indent=1)

    L = ["# 動作素材登記表（產生檔，不要手改）", "",
         "由 `scripts/anim/sync_mixamo_actions.py` 從 `scripts/anim/action_map.py` 產生。**要改對應關係就改 `action_map.py`**，再重跑。",
         "逐檔的來源、雜湊、量測結果在 `docs/素材記錄/動作素材紀錄.json`。動作檔放在 `asset/3d/action/mixamo/<群組>/`（FBX 本體不進 git）。", "",
         "狀態：可直接接＝素材夠；借用相近動作＝沒有專用的先頂著；庫裡沒有＝要另做或另找。",
         "每個槽位的第一個動作是主選，其餘是備選或同槽位的變化（依武器、方向、隨機切換）。", ""]
    for gid, gdesc, slots in G:
        L += ["## %s　%s" % (gid, gdesc), ""]
        for s in slots:
            L.append("- **%s**（%s；%s）%s" % (s["id"], STATUS[s["status"]], WIRE[s["wire"]], s["use"]))
            L.append("  - 動作：%s" % ("、".join(s["clips"]) if s["clips"] else "（無）"))
            if s["note"]:
                L.append("  - 備註：%s" % s["note"])
        L.append("")
    open(REG_MD, "w", encoding="utf-8").write("\n".join(L))
    print("已複製 %d 個、略過（已存在）%d 個；寫入 %s 與 %s" % (copied, skipped, REC, REG_MD))


if __name__ == "__main__":
    main()
