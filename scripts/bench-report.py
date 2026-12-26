"""讀 run-benchmark.ps1 收的 .csv，算每組、每路徑點的平均、P95、最長，並比較各組相對 base 的差異。只讀檔。
用法：python scripts/bench-report.py <runs_資料夾>"""
import sys, glob, os, csv, statistics as st
d = sys.argv[1]; res = {}
for f in sorted(glob.glob(os.path.join(d, '*.csv'))):
    name = os.path.splitext(os.path.basename(f))[0]; by = {}
    for r in csv.DictReader(open(f, encoding='utf-8')): by.setdefault(int(r['waypoint']), []).append(float(r['frame_ms']))
    res[name] = by
def p(v, q): v = sorted(v); return v[min(len(v) - 1, int(len(v) * q))]
for name, by in res.items():
    allv = [x for v in by.values() for x in v]
    print(f'[{name}] 全部：平均 {st.mean(allv):.1f}ms P95 {p(allv,.95):.1f} 最長 {max(allv):.1f}（{1000/st.mean(allv):.1f} fps）')
    for wp, v in sorted(by.items()): print(f'   路徑點{wp}: 平均 {st.mean(v):.1f} P95 {p(v,.95):.1f} 最長 {max(v):.1f} 影格數 {len(v)}')
if 'base' in res:
    b = st.mean([x for v in res['base'].values() for x in v])
    for name, by in res.items():
        if name == 'base': continue
        m = st.mean([x for v in by.values() for x in v]); print(f'{name} 相對 base：{(m-b)/b*100:+.1f}%')
