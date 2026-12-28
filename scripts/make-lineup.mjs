// The README / ficsit.app banner, the 1024px logo and the listing's "What you get" line-up of every building (docs/media).
// From 1024px renders in assets/renders: TELEPORTLOGISTICS_RENDER_SIZE=1024
// TELEPORTLOGISTICS_RENDER_OUTPUT=$PWD/assets/renders TELEPORTLOGISTICS_ICON_CPU=1 blender -b --factory-startup
// --python scripts/render-icons-blender.py   Run: node scripts/make-lineup.mjs   (see brand.mjs for what it needs)
import {banner, draw, lineup, logo} from './brand.mjs';
const render = n => `assets/renders/T_Teleporter${n}_512.png`, ink = '#8A1230';
// [models, name, what it does]
const GROUPS = [
  [['ItemInput', 'ItemOutput'], 'Item Teleporters', 'In and Out, on your belts'],
  [['FluidInput', 'FluidOutput'], 'Fluid Teleporters', 'In and Out, on your pipes'],
  [['Hub'], 'Teleporter Hub', 'Named channels, one window'],
  [['TravelHub'], 'Personnel Teleporter', 'Travel between outposts'],
];
await draw({
  // The old name: the ficsit.app page loads the banner by it.
  'banner-blueprint-white.png': banner({name: 'Teleport Logistics', tagline: 'Long-distance transport for items, fluids and players', floor: '#F5B3BE', ink, modelsLeft: 970,
    models: [[render('TravelHub'), 62, 22, 110], [render('ItemInput'), 0, 2, 84], [render('FluidOutput'), 146, 0, 82]]}),
  'logo.png': logo([[render('TravelHub'), 34, 20, 92], [render('ItemInput'), 0, 0, 72]]),
  'lineup-buildings.png': lineup(ink, GROUPS.map(([models, name, what]) => [models.map(render), name, what]), {columns: 4, picture: 170, name: 21}),
});
