// 用 GPT 包的 runtime.js 在固定時間點輸出每層取樣值（JSON），當 UStyleAClickFXWidget.cpp 曲線的對照標準。
// 用法：node scripts/ui-proc/verify_clickfx_curves.js [變化0|1|2]    （讀取包內 config.json 與 runtime.js，不改任何檔）
const path = require('path'), fs = require('fs');
const pk = path.join(__dirname, '..', '..', 'asset', 'inbox', 'gpt', 'StyleA-click-v1');
const C = JSON.parse(fs.readFileSync(path.join(pk, 'config.json'), 'utf8'));
const R = require(path.join(pk, 'runtime.js'));
const v = parseInt(process.argv[2] || '0', 10);
const out = {};
for (const t of [0, 30, 60, 100, 140, 230, 400, 600, 649]) {
  const s = R.sample(C, { start: 0, variant: v }, t, false);
  out[t] = {
    draw: s.draw.map(d => ({ id: d.id, a: +d.alpha.toFixed(4), s: +d.scale.toFixed(4), ang: +d.angle.toFixed(2), rect: d.rect.map(x => +x.toFixed(1)), rev: +d.reveal.toFixed(4), warp: +d.warp.toFixed(3) })),
    waters: s.waters.map(w => ({ r: +w.radius.toFixed(2), a: +w.alpha.toFixed(4) })),
  };
}
console.log(JSON.stringify(out));
