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

# 鎬：比斧更大的弧、雙側身體扭轉，先高舉再斜下鑿
mine = spec("mine", 1.1,
    [{"name": "windup", "t0": 0.0, "t1": 0.42}, {"name": "strike", "t0": 0.42, "t1": 0.55},
     {"name": "impact_hold", "t0": 0.55, "t1": 0.68}, {"name": "recover", "t0": 0.68, "t1": 1.1}],
    [key(0.0, "smooth"),
     key(0.42, "in", RightArm=[0, 30, 105], RightForeArm=[0, -100, 0], LeftArm=[0, -5, -10], LeftForeArm=[0, -60, 0],
         Spine=[-5, 10, 0], Spine1=[-8, 14, 0], Spine2=[-8, 14, 0], Head=[-4, 0, 0]),
     key(0.55, "out", RightArm=[0, -38, 35], RightForeArm=[0, -15, 0], LeftArm=[0, -35, -25], LeftForeArm=[0, -50, 0],
         Spine=[8, -12, 0], Spine1=[14, -16, 0], Spine2=[12, -16, 0], Head=[8, 0, 0]),
     key(0.68, "smooth", RightArm=[0, -40, 32], RightForeArm=[0, -12, 0], LeftArm=[0, -35, -25], LeftForeArm=[0, -50, 0],
         Spine=[9, -13, 0], Spine1=[15, -17, 0], Spine2=[13, -17, 0], Head=[8, 0, 0]),
     key(1.1, "smooth")],
    "鎬挖礦；【我補的】數值待試玩回饋。LMB 長按時重複播放。", prop_len=65)

for s in (chop, mine):
    json.dump(s, open(os.path.join(HERE, s["id"] + ".json"), "w", encoding="utf-8"), ensure_ascii=False, indent=1)
print("ok")
