// The listing's "What you get" graphic (docs/media/lineup-buildings.png): every building, from its 512px build icon
// (assets/icons, render-icons-blender.py), labelled. Run: node scripts/make-lineup.mjs   (needs Playwright's Chromium;
// CHROME=<path> picks a browser, PLAYWRIGHT=<path to playwright's index.mjs> the library)
import {readFile} from 'node:fs/promises';
const env = process.env;
const {chromium} = await import(env.PLAYWRIGHT ?? '/home/dev/.claude/skills/playwright-skill/node_modules/playwright/index.mjs');
const root = new URL('../', import.meta.url).pathname;
const b64 = async p => (await readFile(root + p)).toString('base64');
const icon = async n => `data:image/png;base64,${await b64(`assets/icons/T_Teleporter${n}_512.png`)}`;
const face = await b64('assets/vendor/OpenSans/OpenSans-Bold.ttf');
// [icons, name, what it does]
const GROUPS = [
  [['ItemInput', 'ItemOutput'], 'Item Teleporters', 'In and Out, on your belts'],
  [['FluidInput', 'FluidOutput'], 'Fluid Teleporters', 'In and Out, on your pipes'],
  [['Hub'], 'Teleporter Hub', 'Named channels, one window'],
  [['TravelHub'], 'Personnel Teleporter', 'Travel between outposts'],
];
for (const g of GROUPS) g[0] = await Promise.all(g[0].map(icon));
const body = `<div style="height:100%;display:flex;align-items:flex-end;justify-content:center;gap:14px;padding:0 10px 30px">
  ${GROUPS.map(([icons, name, what]) => `<div style="text-align:center;white-space:nowrap">
    <div style="display:flex;justify-content:center;gap:0">${icons.map(src => `<img src="${src}" style="width:${icons.length > 1 ? 108 : 150}px">`).join('')}</div>
    <div style="font:700 16px Plate;color:#ebf0ff;margin-top:8px">${name}</div>
    <div style="font:700 12px Plate;color:#9fb3c3;margin-top:3px">${what}</div></div>`).join('')}</div>`;
const css = `@font-face{font-family:Plate;src:url(data:font/ttf;base64,${face});font-weight:700}
*{box-sizing:border-box}body{margin:0;overflow:hidden;width:860px;height:235px;
background:#1a2733;background-image:linear-gradient(rgba(255,255,255,.06) 1px,transparent 1px),linear-gradient(90deg,rgba(255,255,255,.06) 1px,transparent 1px),linear-gradient(rgba(255,255,255,.025) 1px,transparent 1px),linear-gradient(90deg,rgba(255,255,255,.025) 1px,transparent 1px);background-size:100px 100px,100px 100px,20px 20px,20px 20px}
img{filter:drop-shadow(0 14px 18px rgba(0,0,0,.45))}`;
const browser = await chromium.launch(env.CHROME ? {executablePath: env.CHROME} : {});
const page = await browser.newPage({viewport: {width: 860, height: 235}, deviceScaleFactor: 2});
await page.setContent(`<style>${css}</style>${body}`);
await page.evaluate(() => document.fonts.ready);
await page.screenshot({path: root + 'docs/media/lineup-buildings.png'});
await browser.close();
console.log('docs/media/lineup-buildings.png written');
