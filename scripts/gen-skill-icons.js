// 把網頁原型的圖示（SVG 路徑資料）轉成 PNG（白線、透明底、128x128）與 manifest.json。
// 用法：node scripts/gen-skill-icons.js          （需要 Playwright；雲端已預裝）
// 輸出：asset/skill-editor-icons/png/SkEd_<序號>.png 與 asset/skill-editor-icons/manifest.json（key → 檔名）
// 匯入 UE：電腦端在 Editor 內執行 scripts/import_skill_icons.py（Texture2D，放 /Game/SkEdIcons/）。
const fs = require('fs'), path = require('path'), vm = require('vm');
const root = path.join(__dirname, '..');
const html = fs.readFileSync(path.join(root, 'docs/網頁原型/template.html'), 'utf8').split('\n');
const start = html.findIndex(l => l.startsWith('const EMB={'));
let end = html.findIndex(l => l.startsWith("Object.assign(ICON,{'form:Instant'"));
if (start < 0 || end < 0) throw new Error('找不到圖示資料區段');
const src = html.slice(start, end + 1).join('\n') + '\n;globalThis.__out={EMB,MICON,ICON};';
const ctx = { globalThis: null, prevMana: {} }; ctx.globalThis = ctx; vm.createContext(ctx);
vm.runInContext(src, ctx);
const { EMB, MICON, ICON } = ctx.__out;
const all = {};
for (const [k, v] of Object.entries(EMB)) all['emb:' + k] = v;
for (const [k, v] of Object.entries(MICON)) all['mana:' + k] = v;
for (const [k, v] of Object.entries(ICON)) all[k] = v;
// 面板介面用的圖示（網頁原型直接寫在 HTML／renderStat 裡的 svg，不在 ICON 表）。排在排序後的 key 之後，編號不動既有圖示。
const UI_EXTRA = {
  'ui:back': '<path d="M9 14 4 9l5-5M4 9h10a6 6 0 0 1 0 12h-3"/>',
  'ui:json': '<path d="M8 4H5v16h3M16 4h3v16h-3M10 9l4 6M14 9l-4 6"/>',
  'ui:collapse': '<path d="M12 6 6 12l6 6M19 6l-6 6 6 6"/>',
  'ui:ok': '<circle cx="12" cy="12" r="9"/><path d="M8 12.500l3 3 5-6"/>',
  'ui:err': '<circle cx="12" cy="12" r="9"/><path d="M8 8l8 8M16 8l-8 8"/>',
  'ui:warn': '<path d="M12 4 21 20H3z"/><path d="M12 10v4M12 17h.01"/>',
};
for (const [k, v] of Object.entries(UI_EXTRA)) all[k] = v;
// 雲端後來補的圖示（scripts/skill-icons-extra.json）：編號接在最後，不動既有圖；值以 = 開頭表示沿用另一個 key 的圖
const EXTRA = JSON.parse(fs.readFileSync(path.join(__dirname, 'skill-icons-extra.json'), 'utf8'));
const extraKeys = Object.keys(EXTRA).filter(k => !k.startsWith('_') && !(k in all));
for (const k of extraKeys) { const v = EXTRA[k]; all[k] = v.startsWith('=') ? all[v.slice(1)] : v; if (!all[k]) throw new Error('沒有圖可沿用：' + k + ' ← ' + v); }
const keys = Object.keys(all).filter(k => !(k in UI_EXTRA) && !extraKeys.includes(k)).sort().concat(Object.keys(UI_EXTRA)).concat(extraKeys);
const outDir = path.join(root, 'asset/skill-editor-icons');
fs.mkdirSync(path.join(outDir, 'png'), { recursive: true });
const manifest = {};
keys.forEach((k, i) => { manifest[k] = 'SkEd_' + String(i).padStart(3, '0'); });
fs.writeFileSync(path.join(outDir, 'manifest.json'), JSON.stringify(manifest, null, 1));
const inc = keys.map(k => '\t{ "' + k.replace(/\\/g, '\\\\').replace(/"/g, '\\"') + '", "' + manifest[k] + '" },').join('\n');
fs.writeFileSync(path.join(root, 'Plugins/SkillEditorUI/Source/SkillEditorUI/Private/UI/SkEdIconManifest.inc'),
  '// 由 scripts/gen-skill-icons.js 產生，不要手改。圖示 key（同網頁原型的 ICON 表）→ /Game/SkEdIcons/ 下的貼圖名稱。\n' + inc + '\n');
const { chromium } = require('playwright');
(async () => {
  const b = await chromium.launch(); const pg = await b.newPage({ viewport: { width: 128, height: 128 } });
  for (const k of keys) {
    const inner = all[k].replace(/#f9e7b0/gi, '#ffffff');
    const svg = `<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" width="128" height="128" fill="none" stroke="#fff" stroke-width="1.7" stroke-linecap="round" stroke-linejoin="round">${inner}</svg>`;
    await pg.setContent(`<html><body style="margin:0;background:transparent">${svg}</body></html>`);
    await pg.screenshot({ path: path.join(outDir, 'png', manifest[k] + '.png'), omitBackground: true, clip: { x: 0, y: 0, width: 128, height: 128 } });
  }
  await b.close(); console.log('icons:', keys.length);
})();
