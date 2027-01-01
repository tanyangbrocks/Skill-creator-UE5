"""天體系統資料與設定集分頁：python3 scripts/build_celestial_tab.py
編譯並執行 Source/SkillCreatorCore/Tests/dump_celestial_table.cpp，把 CelestialModel.h 的預設資料表輸出成 JSON，
寫進 docs/設定集/index.html 的 `/*CELESTIAL-DATA-BEGIN*/ … END*/` 區塊（const CELESTIAL、CELESTIAL_GAPS）。分頁畫面在 TABS 裡，id 為 celestial。"""
import json, os, re, subprocess, tempfile
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
GAPS = [
    "七顆太陽的名稱、形狀、象徵、週期、升落時間是我補的草案（你已定：各顆獨立週期；光／暗／冰／毒照提案）；細節與數值待確認",
    "星恩與魔神夜已接進玩法（未編譯）：技能經驗、攻擊、移速、採集／怪物掉落、金幣、NPC 好感、暴擊（幸運）、飢餓、擊殺回血、情緒、怪物強度；13 項數值全是我補的，待實測；元素親和（SunAffinity）還沒接到元素傷害",
    "還沒接的星恩：「貪婪之夜」的普通掉落 −15% 只作用在敵人掉落表（寶箱、採集不受影響）；怪物強度 ×1.2 目前只加在「玩家受到的傷害」上（不改怪物血量）",
    "月亮名字〈映月〉與設定文字（你同意由我想）是草案；月色規則與月相規律（平均 9 天、月行疾遲 ±12%）也是草案",
    "神明星座：第 10 位主神用〈佩樂伊奇〉（你已同意）；星座圖騰與每位神明的顏色是我補的；美術交給 GPT（任務 CEL-0～4，說明見 docs/給GPT-天體系統美術.md），尚未開始",
    "天空繪製（太陽圓盤、月亮、星座圖騰）：等 GPT 交付美術後再做；目前只有資料、查詢與 Celestial.Dump 指令",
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
