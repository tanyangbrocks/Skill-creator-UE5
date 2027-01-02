"""捕捉系統資料與設定集分頁：python3 scripts/build_capture_tab.py
編譯並執行 Source/SkillCreatorCore/Tests/dump_capture_table.cpp，把 CaptureModel.h／CompanionSpace.h 的資料表輸出成 JSON，
寫進 docs/設定集/index.html 的 `/*CAPTURE-DATA-BEGIN*/ … END*/` 區塊（const CAPTURE、CAPTURE_GAPS）。分頁畫面在 TABS 裡，id 為 capture。"""
import json, os, re, subprocess, tempfile
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
GAPS = [
    "整套捕捉系統（捕捉模型、工具力修飾、捕捉道具 6 件、獸階級、小生物 20 種、投擲與搖晃流程、眷屬空間資料層與存檔）已寫，全部未編譯未實測；你已回覆 10 項待決定（曲線、狀態倍率、道具力、失敗後果、召喚物不可捕、小生物名單、階級表、天災難度、目擊範圍、工具力改造），數值全是我補的",
    "世界觀相關（之後會調整）：獸階級名稱（初級～天災）、縛靈繩等高階捕捉道具（資料表預留、這次沒做）",
    "通緝系統只留接口：UCaptureSubsystem::OnNpcCaptureAttempt 廣播（捕捉者、被捕 NPC、目擊者清單、位置、成功與否），沒有處理；目擊者目前只收集範圍內（20 格）的 NPC，不檢查視線",
    "被捆住的獸與 NPC 不能移動也不能攻擊（獸的近戰與遠程、NPC 反擊與施法都擋；其他特殊攻擊來源若有再補）；睡眠狀態倍率沒有來源（現有程式沒有睡眠狀態），NPC 睡著的版本之後接",
    "小生物第一版：只依時段與雨天篩選物種、不看群系；不能被打；外觀是引擎內建球體佔位；水中與鑽地的原地不動",
    "眷屬空間只有資料：沒有介面、召喚、派遣、釋放；NPC 被捕時快照全部身份資料（IdentityBlob）以便之後還原",
    "捕捉道具、小生物、捕捉特效都沒有素材（模型、圖示、特效、音效）；已登記素材記錄表 M29～M31",
]
def main():
    src = os.path.join(ROOT, "Source/SkillCreatorCore/Tests/dump_capture_table.cpp")
    exe = os.path.join(tempfile.gettempdir(), "dump_capture_table")
    subprocess.check_call(["g++", "-std=c++17", "-I" + os.path.join(ROOT, "Source/SkillCreatorCore/Public"), src, "-o", exe])
    data = json.loads(subprocess.check_output([exe]).decode("utf-8"))
    block = "/*CAPTURE-DATA-BEGIN*/\nconst CAPTURE = " + json.dumps(data, ensure_ascii=False) + ";\nconst CAPTURE_GAPS = " + json.dumps(GAPS, ensure_ascii=False) + ";\n/*CAPTURE-DATA-END*/"
    p = os.path.join(ROOT, "docs/設定集/index.html")
    s = open(p, encoding="utf-8").read()
    if "/*CAPTURE-DATA-BEGIN*/" in s:
        s = re.sub(r"/\*CAPTURE-DATA-BEGIN\*/.*?/\*CAPTURE-DATA-END\*/", lambda m: block, s, count=1, flags=re.S)
    else:
        i = s.index("const TABS = [")
        s = s[:i] + block + "\n" + s[i:]
    open(p, "w", encoding="utf-8").write(s)
    print("階級 %d、道具 %d、小生物 %d" % (len(data["tiers"]), len(data["devices"]), len(data["critters"])))
if __name__ == "__main__":
    main()
