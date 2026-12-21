// node attachtile.js <LDAttachTile's source> <out.json>: runs the original's
// LDAttachTile (DOMDocument, Layer 1 frame 4) for every tile number with mock
// layers, and writes each tile's shapes: polygons per layer (P: Platforms, S:
// BPlatforms, I: Ice, L: Lava), relative to the tile's top-left, where its
// picture goes (F/B) and the clips it attaches (LDTilePlatforms, BreakableBox...)
const fs = require('fs');
let src = fs.readFileSync(process.argv[2], 'utf8');
function layer(name) {
  return { name, polys: [], cur: null,
    beginFill() { this.cur = []; }, moveTo(x, y) { this.cur.push([x, y]); }, lineTo(x, y) { this.cur.push([x, y]); },
    endFill() { this.polys.push(this.cur); this.cur = null; },
    attachMovie(sym, inst, d, init) { this[inst] = { gotoAndStop() {}, sym }; this.attached = sym; },
    getNextHighestDepth() { return 0; } };
}
const _root = {}; function trace() {}
const out = {};
for (let n = 100; n <= 760; n++) {
  _root.Course = { Platforms: layer('P'), BPlatforms: layer('S'), Ice: layer('I'), Lava: layer('L'), FrontGFX: layer('F'), BackGFX: layer('B'), Water: layer('W') };
  _root.Course.Platforms.invisground = layer('V');
  _root.Course.Platforms.createEmptyMovieClip = () => {};
  _root.LevelTiles = [[n, n], [n, n]];
  eval(src);
  _root.LDAttachTile(1, 1, n);
  const c = _root.Course, rel = p => p.map(([x, y]) => [x, y]);
  out[n] = { S: c.BPlatforms.polys.map(rel), P: c.Platforms.polys.concat(c.Platforms.invisground.polys).map(rel), V: c.Platforms.invisground.polys.length, I: c.Ice.polys.map(rel), L: c.Lava.polys.map(rel),
             gfx: c.FrontGFX.attached ? 'F' : c.BackGFX.attached ? 'B' : '', other: Object.keys(c.Platforms).filter(k => k.startsWith('Tile') || k.match(/Box|Cannon/)) };
  // attachMovie of something other than LDTile (BreakableBox, CannonClip, LDTilePlatforms)
  for (const L of ['Platforms', 'BPlatforms', 'FrontGFX', 'BackGFX'])
    for (const k of Object.keys(c[L])) if (c[L][k] && c[L][k].sym && c[L][k].sym !== 'LDTile') out[n].obj = (out[n].obj || []).concat([L + ':' + c[L][k].sym]);
}
fs.writeFileSync(process.argv[3], JSON.stringify(out));
