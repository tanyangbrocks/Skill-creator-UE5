"""事件播報資料與設定集分頁：python3 scripts/build_broadcast_tab.py
編譯並執行 Source/SkillCreatorCore/Tests/dump_broadcast_table.cpp，把 BroadcastModel.h 的頻道與訊息表輸出成 JSON，
寫進 docs/設定集/index.html 的 `/*BROADCAST-DATA-BEGIN*/ … END*/` 區塊（const BROADCAST、BROADCAST_GAPS）。分頁畫面在 TABS 裡，id 為 broadcast。"""
import json, os, re, subprocess, tempfile
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
GAPS = [
    "整套事件播報（模型、聊天室三色、世界橫幅、12 處提示搬遷、進入遊戲的世界事件）已寫，全部未編譯未實測；顏色與秒數是我補的，你已同意照建議",
    "附近頻道的切磋訊息只在「活動紀錄」開著時才看得到（關閉時只顯示系統與世界）；若要關著也看得到要改歸系統",
    "世界重大事件目前只有〈最璀璨的靈魂降臨在這個世界〉一個（進入遊戲時 1.5 秒後發一次）；之後可加：七曜連珠、魔神夜降臨、首次擊敗 Boss 等（只是提案）",
    "世界事件的橫幅目前只有文字；要不要特效素材（光芒、邊框）放待辦",
    "F2／F3 等純除錯訊息維持 AddOnScreenDebugMessage，正式版看不到（你已決定不處理）",
]
def main():
    src = os.path.join(ROOT, "Source/SkillCreatorCore/Tests/dump_broadcast_table.cpp")
    exe = os.path.join(tempfile.gettempdir(), "dump_broadcast_table")
    subprocess.check_call(["g++", "-std=c++17", "-I" + os.path.join(ROOT, "Source/SkillCreatorCore/Public"), src, "-o", exe])
    data = json.loads(subprocess.check_output([exe]).decode("utf-8"))
    block = "/*BROADCAST-DATA-BEGIN*/\nconst BROADCAST = " + json.dumps(data, ensure_ascii=False) + ";\nconst BROADCAST_GAPS = " + json.dumps(GAPS, ensure_ascii=False) + ";\n/*BROADCAST-DATA-END*/"
    p = os.path.join(ROOT, "docs/設定集/index.html")
    s = open(p, encoding="utf-8").read()
    if "/*BROADCAST-DATA-BEGIN*/" in s:
        s = re.sub(r"/\*BROADCAST-DATA-BEGIN\*/.*?/\*BROADCAST-DATA-END\*/", lambda m: block, s, count=1, flags=re.S)
    else:
        i = s.index("const TABS = [")
        s = s[:i] + block + "\n" + s[i:]
    open(p, "w", encoding="utf-8").write(s)
    print("訊息 %d 則" % len(data["messages"]))
if __name__ == "__main__":
    main()
