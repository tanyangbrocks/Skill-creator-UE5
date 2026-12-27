"""
generate_ui_icons.py — 產生 NPC 頭上的任務標記圖示（透明背景，64×64）
  ICO_UI_QuestAvailable.png  金色「！」＝有任務可接
  ICO_UI_QuestProgress.png   灰色「？」＝進行中
  ICO_UI_QuestReady.png      金色「？」＝可交付
執行：python generate_ui_icons.py  →  再由電腦端 scripts\run-editor-python.ps1 import_icons.py 匯入到 /Game/Icons/
（AI 以腳本繪製；素材記錄表標示「AI 建置」）已存在的檔案會被覆蓋。
"""
from PIL import Image, ImageDraw
import os

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "asset", "icons")
os.makedirs(OUT, exist_ok=True)
S = 64

def blank():
    return Image.new("RGBA", (S, S), (0, 0, 0, 0))

def outline_poly(d, pts, fill, edge=(40, 30, 10, 255)):
    d.polygon(pts, fill=edge)
    # 內縮一點畫填色
    cx = sum(p[0] for p in pts) / len(pts); cy = sum(p[1] for p in pts) / len(pts)
    inner = [(cx + (x - cx) * 0.8, cy + (y - cy) * 0.8) for x, y in pts]
    d.polygon(inner, fill=fill)

def exclaim(fill):
    im = blank(); d = ImageDraw.Draw(im)
    outline_poly(d, [(26, 6), (38, 6), (36, 40), (28, 40)], fill)
    d.ellipse((25, 46, 39, 60), fill=(40, 30, 10, 255)); d.ellipse((27, 48, 37, 58), fill=fill)
    return im

def question(fill):
    im = blank(); d = ImageDraw.Draw(im)
    edge = (40, 30, 10, 255)
    d.arc((14, 4, 50, 38), 200, 20, fill=edge, width=14)
    d.arc((17, 7, 47, 35), 200, 20, fill=fill, width=8)
    d.rectangle((27, 34, 37, 44), fill=edge); d.rectangle((29, 34, 35, 44), fill=fill)
    d.ellipse((25, 46, 39, 60), fill=edge); d.ellipse((27, 48, 37, 58), fill=fill)
    return im

exclaim((255, 214, 64, 255)).save(os.path.join(OUT, "ICO_UI_QuestAvailable.png"))
question((150, 150, 160, 255)).save(os.path.join(OUT, "ICO_UI_QuestProgress.png"))
question((255, 214, 64, 255)).save(os.path.join(OUT, "ICO_UI_QuestReady.png"))
print("done:", OUT)
