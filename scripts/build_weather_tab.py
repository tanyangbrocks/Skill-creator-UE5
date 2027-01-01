"""天氣系統資料與設定集分頁：python3 scripts/build_weather_tab.py
1) 編譯並執行 Source/SkillCreatorCore/Tests/dump_weather_table.cpp，把 WeatherModel.h 的預設天氣資料表輸出成 JSON（資料只有一份，不手抄）
2) 寫進 docs/設定集/index.html 的 `/*WEATHER-DATA-BEGIN*/ … /*WEATHER-DATA-END*/` 區塊（const WEATHER、WEATHER_GAPS）
分頁畫面（render）在 index.html 的 TABS 裡，id 為 weather。"""
import json, os, re, subprocess, sys, tempfile
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
GAPS = [
    "天氣音效（雨聲、風聲、雷聲依距離延遲）：要先有基礎素材，放待辦",
    "世界內的雨雪粒子與素材（Niagara／Fab）、HUD 天氣圖示（現在只有文字）：放待辦",
    "第二批天氣（熱浪、龍捲風、山崩、磁暴）、第三批世界觀天氣（魔力風暴、精神風暴、法則穩定度）還沒做",
    "積雪第一版只鋪 1 tile 薄雪（設計稿 +2 格需要區塊層級積雪，待決定要不要做）",
    "暴風雪的「山地高處」條件要等尖鋒山地群系與高度資料（資料表已預留 Peaks 與高度欄）",
    "元素反應還沒接天氣（雨中火元素變弱、雷元素變強；潮濕狀態本來就有雷傷加成）",
    "敵人、NPC 沒有天氣行為 AI（躲雨、雷雨更兇）；目前天氣符文與情緒讀的是玩家所在位置的天氣",
    "所有預設數值（權重、持續時間、風速、氣溫與空氣品質加減…）都是我補的，要實測後調整；整套程式未編譯未實測",
    "「天體系統」（太陽、月亮、星空、月相）另立待辦，目前用簡化的太陽高度與白天判定",
]
def main():
    src = os.path.join(ROOT, "Source/SkillCreatorCore/Tests/dump_weather_table.cpp")
    exe = os.path.join(tempfile.gettempdir(), "dump_weather_table")
    subprocess.check_call(["g++", "-std=c++17", "-I" + os.path.join(ROOT, "Source/SkillCreatorCore/Public"), src, "-o", exe])
    data = json.loads(subprocess.check_output([exe]).decode("utf-8"))
    block = "/*WEATHER-DATA-BEGIN*/\nconst WEATHER = " + json.dumps(data, ensure_ascii=False) + ";\nconst WEATHER_GAPS = " + json.dumps(GAPS, ensure_ascii=False) + ";\n/*WEATHER-DATA-END*/"
    p = os.path.join(ROOT, "docs/設定集/index.html")
    s = open(p, encoding="utf-8").read()
    if "/*WEATHER-DATA-BEGIN*/" in s:
        s = re.sub(r"/\*WEATHER-DATA-BEGIN\*/.*?/\*WEATHER-DATA-END\*/", lambda m: block, s, count=1, flags=re.S)
    else:
        i = s.index("const TABS = [")
        s = s[:i] + block + "\n" + s[i:]
    open(p, "w", encoding="utf-8").write(s)
    print("天氣資料：%d 種" % len(data["defs"]))
if __name__ == "__main__":
    main()
