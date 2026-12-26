// capture-ui-bases.js — 依 scripts/ui-bases.json 把網頁原型的元件外觀截成透明底 PNG（2x），
// 並產生 C++ 用的邊界清單 SkEdUiBases.inc。通常不直接跑，用 scripts/sync-ui-bases.ps1。
// 只截「底」：文字、圖示、菱形裝飾一律隱藏，由 C++ 自己畫。
const { chromium } = require('playwright');
const path = require('path');
const fs = require('fs');
const root = path.resolve(__dirname, '..');
const OUT = path.join(root, 'asset', 'skill-editor-ui-bases');
const INC = path.join(root, 'Plugins', 'SkillEditorUI', 'Source', 'SkillEditorUI', 'Private', 'UI', 'SkEdUiBases.inc');
fs.mkdirSync(OUT, { recursive: true });
const cfg = JSON.parse(fs.readFileSync(path.join(__dirname, 'ui-bases.json'), 'utf8'));
const PAD = 8, DPR = 2;
const lines = [];

(async () => {
  const b = await chromium.launch();
  const p = await b.newPage({ viewport: { width: 900, height: 600 }, deviceScaleFactor: DPR });
  await p.goto('file:///' + path.join(root, 'docs', '網頁原型', 'index.html').replace(/\\/g, '/'));
  await p.waitForTimeout(800);
  await p.addStyleTag({ content: `
    #__stage{position:fixed;left:40px;top:40px;background:transparent;z-index:99999}
    #__stage>*{margin:0!important;display:block!important;box-sizing:border-box;visibility:visible!important}
    #__stage>*:not(.keepb)::before,#__stage>*:not(.keepa)::after,#__stage>* *::before,#__stage>* *::after{display:none!important}
    #__stage>* *{visibility:hidden!important}
    #__stage .__t{visibility:visible!important}
    #__stage>* .__kp::before,#__stage>* .__kp::after{display:block!important}
    html,body{background:transparent!important}
    body>*:not(#__stage){visibility:hidden!important}
  `});
  for (const d of cfg.bases) {
    let w = d.w, h = d.h, pad = d.pad ?? PAD;
    if (d.file) {
      const f = path.join(OUT, d.file);
      const sz = require('child_process').execFileSync('python', ['-c', `from PIL import Image;im=Image.open(r"${f}");print(im.width,im.height)`]).toString().trim().split(' ');
      w = +sz[0] / DPR - 2 * pad; h = +sz[1] / DPR - 2 * pad;
    } else {
      await p.evaluate(({ html, w, h, css, keep, target, keepTarget }) => {
        document.getElementById('__stage')?.remove();
        const s = document.createElement('div'); s.id = '__stage';
        s.innerHTML = html; document.body.appendChild(s);
        const e = s.firstElementChild; if (target) { const tt = s.querySelector(target); if (tt) { tt.classList.add('__t'); if (keepTarget) tt.classList.add('__kp'); } } (keep || []).forEach(k => e.classList.add(k === 'before' ? 'keepb' : 'keepa')); e.style.width = w + 'px'; e.style.height = h + 'px'; e.style.cssText += ';' + (css || '');
      }, { html: d.html, w, h, css: d.css, keep: d.keep, target: d.target, keepTarget: d.keepTarget });
      const bb = await (await p.$(d.target ? '#__stage ' + d.target : '#__stage>*')).boundingBox();
      const clip = d.clip ? { x: bb.x + d.clip[0], y: bb.y + d.clip[1], width: d.clip[2], height: d.clip[3] }
        : { x: bb.x - pad, y: bb.y - pad, width: bb.width + 2 * pad, height: bb.height + 2 * pad };
      await p.screenshot({ path: path.join(OUT, d.name + '.png'), omitBackground: true, clip });
    }
    // 九宮格邊界（以 CSS px 計，含外擴）→ 像素 → 以圖寬高各自換成比例由 C++ 計算：輸出 px
    const px = d.image ? 0 : (pad + d.slice) * DPR;
    // 貼圖像素大小寫進清單（執行期 GetSizeX 在非同步編譯完成前會回傳 32，不能用來算九宮格邊界）
    const png = fs.readFileSync(path.join(OUT, d.name + '.png'));
    lines.push(`{ TEXT("${d.name}"), ${px.toFixed(1)}f, ${png.readUInt32BE(16)}, ${png.readUInt32BE(20)} },`);
    console.log('OK', d.name);
  }
  await b.close();
  fs.writeFileSync(INC, '// 由 scripts/capture-ui-bases.js 產生，勿手改。名稱, 九宮格邊界（圖上像素）\n' + lines.join('\n') + '\n');
})();
