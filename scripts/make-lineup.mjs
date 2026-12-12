// The README / ficsit.app banner, the ficsit.app logo (docs/publishing/media, not in git) and the listing's "What you get"
// graphic of every building, labelled. From 1024px renders in assets/renders: TELEPORTLOGISTICS_RENDER_SIZE=1024
// TELEPORTLOGISTICS_RENDER_OUTPUT=$PWD/assets/renders TELEPORTLOGISTICS_ICON_CPU=1 blender -b --factory-startup
// --python scripts/render-icons-blender.py   Run: node scripts/make-lineup.mjs   (needs Playwright's Chromium; CHROME=<path> picks a browser, PLAYWRIGHT=<path to playwright's index.mjs> the library)
import {mkdir, readFile} from 'node:fs/promises';
const env = process.env;
const {chromium} = await import(env.PLAYWRIGHT ?? '/home/dev/.claude/skills/playwright-skill/node_modules/playwright/index.mjs');
const root = new URL('../', import.meta.url).pathname;
const b64 = async p => (await readFile(root + p)).toString('base64');
const icon = async n => `data:image/png;base64,${await b64(`assets/renders/T_Teleporter${n}_512.png`)}`;
const face = await b64('assets/vendor/OpenSans/OpenSans-Bold.ttf');
// [icons, name, what it does]
const GROUPS = [
  [['ItemInput', 'ItemOutput'], 'Item Teleporters', 'In and Out, on your belts'],
  [['FluidInput', 'FluidOutput'], 'Fluid Teleporters', 'In and Out, on your pipes'],
  [['Hub'], 'Teleporter Hub', 'Named channels, one window'],
  [['TravelHub'], 'Personnel Teleporter', 'Travel between outposts'],
];
for (const g of GROUPS) g[0] = await Promise.all(g[0].map(icon));
const lineup = `<div style="height:100%;display:flex;align-items:flex-end;justify-content:center;gap:22px;padding:0 10px 24px">
  ${GROUPS.map(([icons, name, what]) => `<div style="text-align:center;white-space:nowrap">
    <div style="display:flex;justify-content:center;align-items:flex-end;gap:10px">${icons.map(src => `<img src="${src}" style="width:${icons.length > 1 ? 112 : 150}px">`).join('')}</div>
    <div style="font:700 16px Plate;color:#ebf0ff;margin-top:8px">${name}</div>
    <div style="font:700 12px Plate;color:#9fb3c3;margin-top:3px">${what}</div></div>`).join('')}</div>`;
const [ITEM, FLUID, HUB, TRAVEL] = [GROUPS[0][0][0], GROUPS[1][0][0], GROUPS[2][0][0], GROUPS[3][0][0]];
const banner = `<div style="display:flex;align-items:center;justify-content:space-between;height:100%;padding:0 50px 0 90px">
  <div><div style="font:700 14px Plate;letter-spacing:.3em;color:#7f97aa;margin-bottom:18px">SCHEMATIC // TELEPORTATION</div>
    <div style="font:700 72px/1 Plate;letter-spacing:.055em;color:#f2f4f6">TELEPORT<br>LOGISTICS</div>
    <div style="white-space:nowrap;font-size:26px;color:#c9d6e0;margin-top:20px">Items, fluids and Pioneers, anywhere on the map.</div></div>
  <div style="display:flex;align-items:center;gap:26px">${[ITEM, HUB, TRAVEL].map(src => `<img src="${src}" style="width:255px">`).join('')}</div></div>`;
const logo = `<div style="position:relative;height:100%;text-align:center;font:700 74px/1 Plate;color:#f2f4f6;text-shadow:0 4px 10px #0009">
  <div style="position:absolute;top:30px;width:100%">TELEPORT</div><div style="position:absolute;bottom:28px;width:100%">LOGISTICS</div>
  <img src="${ITEM}" style="position:absolute;left:30px;top:88px;width:300px"><img src="${FLUID}" style="position:absolute;right:26px;top:205px;width:215px"></div>`;
const pages = {'docs/media/lineup-buildings.png': [860, 235, lineup], 'docs/media/banner-blueprint-white.png': [1600, 400, banner],
  'docs/publishing/media/logo-blueprint-white.png': [512, 512, logo]};
const css = `@font-face{font-family:Plate;src:url(data:font/ttf;base64,${face});font-weight:700}
*{box-sizing:border-box}body{margin:0;overflow:hidden;font-family:Arial,sans-serif;
background:#1a2733;background-image:linear-gradient(rgba(255,255,255,.06) 1px,transparent 1px),linear-gradient(90deg,rgba(255,255,255,.06) 1px,transparent 1px),linear-gradient(rgba(255,255,255,.025) 1px,transparent 1px),linear-gradient(90deg,rgba(255,255,255,.025) 1px,transparent 1px);background-size:100px 100px,100px 100px,20px 20px,20px 20px}
img{filter:drop-shadow(0 14px 18px rgba(0,0,0,.45))}`;
const browser = await chromium.launch(env.CHROME ? {executablePath: env.CHROME} : {});
await mkdir(root + 'docs/publishing/media', {recursive: true});
for (const [name, [width, height, body]] of Object.entries(pages)) {
  const page = await browser.newPage({viewport: {width, height}, deviceScaleFactor: 2});
  await page.setContent(`<style>${css}body{width:${width}px;height:${height}px}</style>${body}`);
  await page.evaluate(() => document.fonts.ready);
  await page.screenshot({path: root + name});
  await page.close();
  console.log(name, 'written');
}
await browser.close();
