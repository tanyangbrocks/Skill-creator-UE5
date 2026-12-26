"""Insights 匯出的 ev_*.csv + timers.csv → 各執行緒耗時前 N 名（總時間、次數、單次最長、自身時間）。只讀檔。
匯出用法見 scripts/export-insights.ps1。
用法：python scripts/insights-report.py <Bench資料夾> [前N名=15]"""
import sys, csv, os, collections
d = sys.argv[1]; top = int(sys.argv[2]) if len(sys.argv) > 2 else 15
names = {int(r['Id']): r['Name'] for r in csv.DictReader(open(os.path.join(d, 'timers.csv'), encoding='utf-8-sig'))}
for f in ('ev_game.csv', 'ev_render.csv', 'ev_gpu.csv'):
    p = os.path.join(d, f)
    if not os.path.exists(p): continue
    tot = collections.Counter(); cnt = collections.Counter(); mx = collections.defaultdict(float); selft = collections.Counter()
    stack = {}   # (thread,depth)->timer
    dur_by_parent = collections.Counter()
    rows = list(csv.DictReader(open(p, encoding='utf-8')))
    last_at_depth = {}
    for r in rows:
        t = int(r['TimerId']); du = float(r['Duration'])
        dep = int(r['Depth']); th = r['ThreadId']
        if du != du or du == float('inf') or du < 0: continue
        tot[t] += du; cnt[t] += 1; mx[t] = max(mx[t], du)
        selft[t] += du
        if dep > 0:
            par = last_at_depth.get((th, dep - 1))
            if par is not None: selft[par] -= du
        last_at_depth[(th, dep)] = t
    fin = [float(r['EndTime']) for r in rows if float(r['EndTime']) < 1e9]
    span = (max(fin) - float(rows[0]['StartTime'])) if rows else 0
    print(f'\n== {f}（{len(rows)} 事件，時間跨度 {span:.0f} 秒）依「自身時間」排序前 {top}')
    for t, v in selft.most_common(top):
        print(f'  {v*1000:10.0f}ms 自身｜總 {tot[t]*1000:9.0f}ms｜{cnt[t]:7d} 次｜單次最長 {mx[t]*1000:8.1f}ms｜{names.get(t, t)}')
