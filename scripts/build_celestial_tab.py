"""天體系統資料與設定集分頁：python3 scripts/build_celestial_tab.py
編譯並執行 Source/SkillCreatorCore/Tests/dump_celestial_table.cpp，把 CelestialModel.h 的預設資料表輸出成 JSON，
寫進 docs/設定集/index.html 的 `/*CELESTIAL-DATA-BEGIN*/ … END*/` 區塊（const CELESTIAL、CELESTIAL_GAPS）。分頁畫面在 TABS 裡，id 為 celestial。"""
import json, os, re, subprocess, tempfile
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
GAPS = [
    "七顆太陽的名稱、形狀、象徵、週期、升落時間是我補的草案（你已定：規律用各顆獨立週期）；光／暗／冰／毒的處理你已同意照我的提案（光＝七曜連珠、暗＝魔神夜、冰＝月光、毒＝貝拉詭達夜），細節與數值待確認",
    "星恩與魔神詛咒（13 項效果、怪物強度 ×1.2）你同意由我定；數值全是我補的，待實測；目前只有資料與 GetNightEffect 查詢，還沒接到戰鬥、掉落、經驗、移速等玩法端",
    "月亮名字〈映月〉與設定文字你同意由我想，是草案，待確認；月色規則與月相規律（平均 9 天、月行疾遲 ±12%）也是草案",
    "神明星座：第 10 位主神用〈佩樂伊奇〉（你已同意）；星座圖騰（燈塔、劍、麥穗…）與每位神明的顏色是我補的",
    "天空繪製（太陽圓盤、月亮、星座圖騰）：你決定這批不做、之後要有美術；目前只有資料、查詢與 Celestial.Dump 指令；整套程式未編譯未實測",
    "天氣目前用的簡化太陽高度與 UGameClockSubsystem 的白天判定（04:30～19:30）尚未改讀天體系統；元素親和（SunAffinity）也還沒接到元素傷害",
]
def main():
    src = os.path.join(ROOT, "Source/SkillCreatorCore/Tests/dump_celestial_table.cpp")
    exe = os.path.join(tempfile.gettempdir(), "dump_celestial_table")
    subprocess.check_call(["g++", "-std=c++17", "-I" + os.path.join(ROOT, "Source/SkillCreatorCore/Public"), src, "-o", exe])
    data = json.loads(subprocess.check_output([exe]).decode("utf-8"))
    block = "/*CELESTIAL-DATA-BEGIN*/\nconst CELESTIAL = " + json.dumps(data, ensure_ascii=False) + ";\nconst CELESTIAL_GAPS = " + json.dumps(GAPS, ensure_ascii=False) + ";\n/*CELESTIAL-DATA-END*/"
    p = os.path.join(ROOT, "docs/設定集/index.html")
    s = open(p, encoding="utf-8").read()
    if "/*CELESTIAL-DATA-BEGIN*/" in s:
        s = re.sub(r"/\*CELESTIAL-DATA-BEGIN\*/.*?/\*CELESTIAL-DATA-END\*/", lambda m: block, s, count=1, flags=re.S)
    else:
        i = s.index("const TABS = [")
        s = s[:i] + block + "\n" + s[i:]
    open(p, "w", encoding="utf-8").write(s)
    print("太陽 %d、星座 %d" % (len(data["suns"]), len(data["gods"])))
if __name__ == "__main__":
    main()
