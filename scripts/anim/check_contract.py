"""骨架契約檢查：dump_anim_info.py 輸出的 JSON（或任何骨頭名稱清單）是否符合 Mixamo 標準 65 骨。
用法：python3 scripts/anim/check_contract.py docs/動作/analysis/Ch09_nonPBR.json
也可在程式裡 import：check(names) → (缺少的骨頭, 多出的骨頭)。新模型（P5）匯入前必跑。"""
import sys, os, json
sys.path.insert(0, os.path.dirname(__file__))
import skeleton as sk

def strip(n):
    if n.startswith("mixamorig"):
        for sep in (":", "_"):
            if sep in n: return n.split(sep, 1)[1]
    return n

def check(names):
    got = {strip(n) for n in names}
    need = set(sk.NAMES)
    return sorted(need - got), sorted(got - need)

if __name__ == "__main__":
    d = json.load(open(sys.argv[1], encoding="utf-8"))
    names = [b["name"] for b in d["skeleton"]] if isinstance(d, dict) else d
    missing, extra = check(names)
    print("缺少：", missing or "無"); print("多出：", extra or "無")
    sys.exit(1 if missing else 0)
