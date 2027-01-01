"""產生 chop.json（斧砍樹）與 mine.json（鎬挖礦）的動作規格。數字調整請改這裡再重跑，不要手改 JSON。
座標與約定見 docs/動作/工具說明.md 第三節；目標：手持工具（握法 hold_tool，單手持）；斧＝側邊橫砍、鎬＝過頂下鑿；都有預備、出手、卡住停頓、拉回。"""
import json, os
HERE = os.path.dirname(os.path.abspath(__file__))
BASE = {"RightArm": [0, 0, -72], "RightForeArm": [0, -6, 0], "LeftArm": [0, 0, -72], "LeftForeArm": [0, -6, 0],
        "Spine": [0, 0, 0], "Spine1": [0, 0, 0], "Spine2": [0, 0, 0], "Head": [0, 0, 0]}

def key(t, ease, **b):
    bones = {k: list(v) for k, v in BASE.items()}
    bones.update({k: list(v) for k, v in b.items()})
    return {"t": t, "ease": ease, "root": {"pos": [0, 0, 0], "rot": [0, 0, 0]}, "bones": bones}

def spec(id_, dur, phases, keys, note, prop_len=60):
    return {"id": id_, "fps": 30, "duration": dur, "loop": False, "base": "idle",
            "prop": {"bone": "RightHand", "offset": [0, 0, prop_len]}, "phases": phases, "keys": keys, "_note": note}

# 斧：從側邊橫砍樹幹。身體先向右後扭、斧抬到肩高後方（預備）→ 擰腰把斧從側面掄過身體（出手）→ 砍進樹幹停頓 → 拉回
chop = spec("chop", 1.1,
    [{"name": "windup", "t0": 0.0, "t1": 0.4}, {"name": "strike", "t0": 0.4, "t1": 0.55},
     {"name": "impact_hold", "t0": 0.55, "t1": 0.7}, {"name": "recover", "t0": 0.7, "t1": 1.1}],
    [key(0.0, "smooth"),
     key(0.4, "in", RightArm=[0, 42, 25], RightForeArm=[0, -65, 0], LeftArm=[0, 15, -35], LeftForeArm=[0, -40, 0],
         Spine=[0, -8, 0], Spine1=[-2, -20, 0], Spine2=[-2, -20, 0], Head=[0, 8, 0]),
     key(0.55, "out", RightArm=[0, -72, 8], RightForeArm=[0, -18, 0], LeftArm=[0, -45, -18], LeftForeArm=[0, -35, 0],
         Spine=[3, 10, 0], Spine1=[6, 24, 0], Spine2=[5, 24, 0], Head=[0, -10, 0]),
     key(0.7, "smooth", RightArm=[0, -76, 6], RightForeArm=[0, -15, 0], LeftArm=[0, -48, -16], LeftForeArm=[0, -35, 0],
         Spine=[3, 11, 0], Spine1=[6, 26, 0], Spine2=[5, 26, 0], Head=[0, -10, 0]),
     key(1.1, "smooth")],
    "斧砍樹（側邊橫砍）；【我補的】數值待試玩回饋。出手 0.4–0.55 s，砍進去停頓 0.15 s。")

# 鎬（2027-01-02 重做；原本是過頂下鑿，使用者說像在掀地板）：像用撬棍撬，但方向是「由上往下」。
# 預備：雙手把鎬握在胸前、尖端朝前，身體微後仰 → 送出：手臂往前伸直，把尖端頂進岩面（短而快）→ 撬壓：身體前傾、雙手由上往下壓，
# 手從胸口高度壓到腰際（手的軌跡向下）→ 停頓（卡住）→ 拉回。不再高舉過頭。
mine = spec("mine", 1.2,
    [{"name": "windup", "t0": 0.0, "t1": 0.3}, {"name": "thrust", "t0": 0.3, "t1": 0.42},
     {"name": "pry_down", "t0": 0.42, "t1": 0.66}, {"name": "hold", "t0": 0.66, "t1": 0.78},
     {"name": "recover", "t0": 0.78, "t1": 1.2}],
    [key(0.0, "smooth"),
     key(0.3, "in", RightArm=[0, -55, 28], RightForeArm=[0, -62, 0], LeftArm=[0, -50, 22], LeftForeArm=[0, -60, 0],
         Spine=[-3, 0, 0], Spine1=[-4, 0, 0], Spine2=[-4, 0, 0], Head=[0, 0, 0]),
     key(0.42, "out", RightArm=[0, -86, 8], RightForeArm=[0, -8, 0], LeftArm=[0, -82, 4], LeftForeArm=[0, -10, 0],
         Spine=[5, 0, 0], Spine1=[7, 0, 0], Spine2=[6, 0, 0], Head=[2, 0, 0]),
     key(0.66, "smooth", RightArm=[0, -80, -34], RightForeArm=[0, -16, 0], LeftArm=[0, -76, -38], LeftForeArm=[0, -18, 0],
         Spine=[14, 0, 0], Spine1=[18, 0, 0], Spine2=[16, 0, 0], Head=[8, 0, 0]),
     key(0.78, "smooth", RightArm=[0, -80, -36], RightForeArm=[0, -15, 0], LeftArm=[0, -76, -40], LeftForeArm=[0, -17, 0],
         Spine=[15, 0, 0], Spine1=[19, 0, 0], Spine2=[17, 0, 0], Head=[8, 0, 0]),
     key(1.2, "smooth")],
    "鎬挖礦（往前撬、由上往下壓）；【我補的】數值待試玩回饋。送出 0.3–0.42 s，下壓 0.42–0.66 s，停頓 0.12 s。LMB 長按時重複播放。", prop_len=65)

mine["anim_key"] = "MinePry"   # 新名字：舊的 AS_Mine.fbx（過頂下鑿）是已提交的檔案，不覆蓋；ActionDef 的 mine 改指向 MinePry
for s in (chop, mine):
    json.dump(s, open(os.path.join(HERE, s["id"] + ".json"), "w", encoding="utf-8"), ensure_ascii=False, indent=1)
print("ok")
