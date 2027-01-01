"""天體系統資料與設定集分頁：python3 scripts/build_celestial_tab.py
編譯並執行 Source/SkillCreatorCore/Tests/dump_celestial_table.cpp，把 CelestialModel.h 的預設資料表輸出成 JSON，
寫進 docs/設定集/index.html 的 `/*CELESTIAL-DATA-BEGIN*/ … END*/` 區塊（const CELESTIAL、CELESTIAL_GAPS）。分頁畫面在 TABS 裡，id 為 celestial。"""
import json, os, re, subprocess, tempfile
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
GAPS = [
    "七顆太陽的名稱、形狀、象徵、出現週期全是我補的草案；11 種元素只對應了 7 種（冰、光、暗、毒沒有太陽）：要不要改成複合太陽、或讓其他元素由月亮與星座代表",
    "太陽出現規律（每顆獨立週期）是我提的草案，你還沒決定；另有備選：七曜輪值、蒼和曆月份、元素相生相剋",
    "神明星座：十大主神教派設定集只列了 9 位，第 10 位我暫用〈佩樂伊奇〉；星座圖騰（燈塔、劍、麥穗…）與每位神明的顏色、星恩都是我補的",
    "月亮的顏色規則（銀白往當晚神明顏色偏）與月相規律（平均 9 天、月行疾遲 ±12%）是草案；新月夜（魔神夜）與滿月夜（諦紫辰垂象）的設計待你確認",
    "天空繪製（太陽圓盤、月亮、星座圖騰）還沒做；目前只有資料、查詢與 Celestial.Dump 指令；整套程式未編譯未實測",
    "天體對玩法的影響（元素親和加成、月相與星恩、天氣的 UV 與氣溫）只有提案，沒有接線",
    "天氣目前用的簡化太陽高度與 UGameClockSubsystem 的白天判定（04:30～19:30）尚未改讀天體系統",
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
