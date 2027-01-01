// node bygg.mjs                       hela filmen, 1280×720
// node bygg.mjs --stillbild 2,7,12.5  enstaka ögonblick (sekunder) → ut/stillbilder
// node bygg.mjs --w 1920 --prov 16    större och finare
// node bygg.mjs --staende              stående 9:16 (--w 1080 för full storlek)
// node bygg.mjs --ny-figur             läs in figuren på nytt ur build/lcd146/
import http from 'http'; import fs from 'fs'; import path from 'path'; import { spawn, execFileSync } from 'child_process'; import { fileURLToPath } from 'url';
import * as M from './manus.js';
const HAR = path.dirname(fileURLToPath(import.meta.url)), a = process.argv.slice(2), arg = (n, d) => a.includes('--' + n) ? a[a.indexOf('--' + n) + 1] : d;
const sta = a.includes('--staende'), still = arg('stillbild'), w = +arg('w', sta ? 720 : 1280), prov = +arg('prov', 8), dir = path.join(HAR, 'ut', (still ? 'stillbilder' : 'rutor') + (sta ? '-staende' : ''));
fs.rmSync(dir, { recursive: true, force: true }); fs.mkdirSync(dir, { recursive: true });
const figurfil = path.join(HAR, '..', '..', 'build', 'lcd146', 'astro_fan_display.3mf');
for (const [namn, id] of [['figure', 1], ['cap', 4]]) {
    const bin = path.join(HAR, 'tillgangar', namn + '.bin'); if (fs.existsSync(bin) && !a.includes('--ny-figur')) continue;
    if (!fs.existsSync(figurfil)) { console.error('Figuren saknas. Kör först build.py lcd146 i repots rot.'); process.exit(1); }
    execFileSync('/bin/sh', ['-c', 'unzip -p "$1" "3D/Objects/$2.model" | "$3" "$4" "$5" "$6"', 'sh', figurfil, namn, process.execPath, path.join(HAR, 'figur.mjs'), bin, String(id)], { stdio: 'inherit' });
}
const lista = still ? still.split(',').map(s => Math.round(+s * M.FPS)) : Array.from({ length: Math.round(M.LANGD_S * M.FPS) }, (_, i) => i);
const typ = { '.html': 'text/html', '.js': 'text/javascript' };
const kropp = r => new Promise(k => { const d = []; r.on('data', x => d.push(x)); r.on('end', () => k(Buffer.concat(d))); });
let klar; const fardig = new Promise(r => klar = r);
const srv = http.createServer(async (rq, rs) => {
    const u = decodeURIComponent(new URL(rq.url, 'http://x').pathname);
    if (rq.method === 'POST') { const b = await kropp(rq); if (u === '/logg') { console.log('[film]', b.toString()); if (b.toString().startsWith('FEL')) klar(1); } else if (u === '/klar') klar(0); else if (/^\/ruta\/\d+$/.test(u)) fs.writeFileSync(path.join(dir, u.slice(6).padStart(4, '0') + '.jpg'), b); return rs.end(); }
    if (u === '/rutor') return rs.end(JSON.stringify(lista));
    const f = path.join(HAR, u); if (!f.startsWith(HAR + path.sep) || !fs.existsSync(f) || !fs.statSync(f).isFile()) { rs.statusCode = 404; return rs.end(); }
    rs.setHeader('content-type', typ[path.extname(f)] || 'application/octet-stream'); fs.createReadStream(f).pipe(rs);
});
await new Promise(r => srv.listen(0, '127.0.0.1', r));
const profil = fs.mkdtempSync(path.join(process.env.TMPDIR || '/tmp', 'hejaklack-film-'));
const chrome = spawn('/Applications/Google Chrome.app/Contents/MacOS/Google Chrome', ['--headless=new', '--use-angle=metal', '--enable-gpu', '--no-first-run', '--disable-extensions', '--disable-background-timer-throttling', `--user-data-dir=${profil}`, `http://127.0.0.1:${srv.address().port}/film.html?w=${w}&prov=${prov}${sta ? '&format=staende' : ''}`], { stdio: 'ignore' });
const kod = await fardig; chrome.kill(); srv.close(); if (kod) process.exit(1);
if (!still) {
    const koda = path.join(HAR, 'ut', 'koda'); execFileSync('swiftc', ['-O', path.join(HAR, 'koda.swift'), '-o', koda], { stdio: ['ignore', 'inherit', 'ignore'] });
    const fil = path.join(HAR, 'ut', `hejaklack-produktfilm${sta ? '-staende' : ''}${w < 1080 || w === 1280 ? '-utkast' : ''}.mp4`);
    execFileSync(koda, [dir, path.join(HAR, 'tillgangar', 'lone-skate-glide.mp3'), fil, M.FPS, M.MUSIK.start_s, M.LANGD_S, M.TONA_IN_S, M.MUSIK.tona_ut_s].map(String), { stdio: 'inherit' });
}
process.exit(0);
