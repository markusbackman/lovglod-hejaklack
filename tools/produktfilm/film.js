// Renderar filmen ruta för ruta i webbläsaren: three.js, flera prov per ruta som ger
// mjuka skuggor, skärpedjup och rörelseoskärpa. Rutorna skickas till bygg.mjs.
import * as THREE from 'three';
import * as M from './manus.js';
import { Face, SIZE } from './tillgangar/ansikte/face.js';

const q = new URLSearchParams(location.search);
const W = +(q.get('w') || 1280), STA = q.get('format') === 'staende', H = STA ? W * 16 / 9 : W * 9 / 16, PROV = +(q.get('prov') || 8);
const log = s => fetch('/logg', { method: 'POST', body: String(s) });
addEventListener('error', e => log('FEL ' + e.message)); addEventListener('unhandledrejection', e => log('FEL ' + (e.reason?.stack || e.reason)));

// Slumpen är låst, så samma manus ger samma film.
let fro = 7; Math.random = () => { fro = (fro * 1664525 + 1013904223) >>> 0; return fro / 4294967296; };
const halton = (i, b) => { let f = 1, r = 0; while (i > 0) { f /= b; r += f * (i % b); i = Math.floor(i / b); } return r; };
const kurva = (k, t) => { if (t <= k[0][0]) return k[0][1]; for (let i = 1; i < k.length; i++) if (t < k[i][0]) { const [a, x] = k[i - 1], [b, y] = k[i]; return x + (y - x) * (t - a) / (b - a); } return k.at(-1)[1]; };

const R = new THREE.WebGLRenderer({ antialias: false, preserveDrawingBuffer: true, powerPreference: 'high-performance' });
R.setSize(W, H); R.shadowMap.enabled = true; R.shadowMap.type = THREE.PCFShadowMap; R.shadowMap.autoUpdate = false;
R.toneMapping = THREE.NoToneMapping;
const scen = new THREE.Scene(); scen.background = new THREE.Color(0);

// ── Figuren ── byggs i 1,45× men visas i filmens mått (1,7×), så att kameror, ljus och
// konfetti inte behöver ändras när figurens storlek gör det. Måtten följer build.py (lcd146).
const SKALA = 1.7 / 1.45, FRAM = -39.39 * 1.7 + 45.85;      // läppens framsida: face_y i build.py
const FONSTER = { r: 18.68 * SKALA, y: FRAM + 1.6 * SKALA + .04, z: 50.06 * 1.7 };
const srgb = (r, g, b) => new THREE.Color().setRGB(r, g, b, THREE.SRGBColorSpace);
const plast = (f, rough) => new THREE.MeshPhysicalMaterial({ color: f, roughness: rough, specularIntensity: .8 });
const MAT = [plast(srgb(.075, .30, .20), .46), plast(srgb(.97, .80, .09), .44), plast(srgb(.045, .047, .05), .42), plast(srgb(.93, .93, .90), .42)];
// Läppen runt skärmen är ett plant snitt med långa trianglar. Den får egna hörn, annars
// smetas skuggningen ut i ränder när normalerna räknas ihop med visirets väggar.
function plattaLappen(pos, idx) {
    const Y = FRAM, nya = new Map(), extra = [], n = pos.length / 3;
    for (let i = 0; i < idx.length; i += 3) {
        if (![0, 1, 2].every(k => Math.abs(pos[idx[i + k] * 3 + 1] - Y) < .02)) continue;
        for (let k = 0; k < 3; k++) { const v = idx[i + k]; if (!nya.has(v)) { nya.set(v, n + extra.length / 3); extra.push(pos[v * 3], pos[v * 3 + 1], pos[v * 3 + 2]); } idx[i + k] = nya.get(v); }
    }
    const p = new Float32Array(pos.length + extra.length); p.set(pos); p.set(extra, pos.length); return p;
}
async function del(namn) {
    const b = await (await fetch(`tillgangar/${namn}.bin`)).arrayBuffer(), h = new Uint32Array(b, 0, 5);
    let pos = new Float32Array(b, 20, h[0] * 3).slice();
    for (let i = 0; i < pos.length; i += 3) { pos[i] = pos[i] * SKALA - 49.402; pos[i + 1] = pos[i + 1] * SKALA + 45.85; pos[i + 2] *= SKALA; }
    const n = h[1] + h[2] + h[3] + h[4], idx = new Uint32Array(b, 20 + h[0] * 12, n).slice();
    pos = plattaLappen(pos, idx);
    const g = new THREE.BufferGeometry();
    g.setAttribute('position', new THREE.BufferAttribute(pos, 3)); g.setIndex(new THREE.BufferAttribute(idx, 1));
    let o = 0; for (let c = 0; c < 4; c++) { g.addGroup(o, h[c + 1], c); o += h[c + 1]; }
    g.computeVertexNormals();
    const m = new THREE.Mesh(g, MAT); m.castShadow = m.receiveShadow = true; m.frustumCulled = false; scen.add(m);
}

// ── Skärmen ──
const duk = document.createElement('canvas'); duk.width = duk.height = SIZE * 2;
const dg = duk.getContext('2d', { willReadFrequently: true });
const tex = new THREE.CanvasTexture(duk); tex.colorSpace = THREE.SRGBColorSpace; tex.anisotropy = 8;
const skarmMat = new THREE.MeshBasicMaterial({ map: tex });
const skarm = new THREE.Mesh(new THREE.CircleGeometry(FONSTER.r + .02, 96), skarmMat);
skarm.rotation.x = Math.PI / 2; skarm.position.set(0, FONSTER.y, FONSTER.z); scen.add(skarm);
const glod = new THREE.PointLight(0xffffff, 0, 0, 2); glod.position.set(0, FONSTER.y - 21, FONSTER.z - .7); scen.add(glod);
const fx = new Face();
let nastaHandelse = 0, ansTid = 0;
function ansikte(t) {
    while (ansTid <= t + 1e-6) {
        while (nastaHandelse < M.ANSIKTE.length && M.ANSIKTE[nastaHandelse][0] <= ansTid + 1e-6) M.ANSIKTE[nastaHandelse++][1](fx);
        fx.world.now = new Date(+fx.world.now + 1000 / 60); fx.update(1 / 60); ansTid += 1 / 60;
    }
}
const liten = document.createElement('canvas'); liten.width = liten.height = 16; const lg = liten.getContext('2d', { willReadFrequently: true });
function ritaSkarm(t) {
    dg.setTransform(1, 0, 0, 1, 0, 0); dg.fillStyle = '#000'; dg.fillRect(0, 0, duk.width, duk.height);
    dg.save(); dg.scale(2, 2); fx.render(dg); dg.restore(); tex.needsUpdate = true;
    lg.drawImage(duk, 0, 0, 16, 16); const d = lg.getImageData(0, 0, 16, 16).data; let r = 0, g = 0, b = 0;
    for (let i = 0; i < d.length; i += 4) { r += d[i] ** 2; g += d[i + 1] ** 2; b += d[i + 2] ** 2; }
    const s = kurva(M.SKARM, t), k = 1 / (256 * 65025);
    skarmMat.color.setScalar(1.9 * s); glod.color.setRGB(r * k, g * k, b * k); glod.intensity = 5200 * s;
}

// ── Studion ── lamporna är ytor: varje prov lyser från en egen punkt på ytan.
const mitt = new THREE.Vector3(0, 0, 62);
function lampa(pos, bredd, hojd, styrka, farg, sida, karta) {
    const l = new THREE.SpotLight(farg, styrka, 0, .35, .3, 0); l.castShadow = true; l.shadow.mapSize.set(karta, karta);
    l.shadow.camera.near = 50; l.shadow.camera.far = 1400; l.shadow.bias = -.0006; l.shadow.normalBias = .25;
    l.target.position.copy(mitt); scen.add(l, l.target);
    const p = new THREE.Vector3(...pos), n = mitt.clone().sub(p).normalize(), h = new THREE.Vector3().crossVectors(n, new THREE.Vector3(0, 0, 1)).normalize(), u = new THREE.Vector3().crossVectors(h, n);
    return { l, p, h, u, bredd, hojd, styrka, sida };
}
const LAMPOR = [
    lampa([-460, -435, 485], 560, 360, 4.2, new THREE.Color(1, .97, .93), 'fyll', 1024),
    lampa([50, -50, 665], 460, 460, 1.1, new THREE.Color(1, 1, 1), 'fyll', 1024),
    lampa([-280, 280, 165], 60, 460, 5.0, new THREE.Color(.85, .92, 1), 'kant', 1024),
    lampa([305, 255, 185], 60, 460, 5.0, new THREE.Color(.85, .92, 1), 'kant', 1024),
];

// ── Konfettin ── varje bit har sin egen bana, räknad direkt ur tiden.
const KN = M.KONFETTI.antal, bitar = [];
const konf = new THREE.InstancedMesh(new THREE.PlaneGeometry(5.2, 3.4), new THREE.MeshPhysicalMaterial({ roughness: .38, side: THREE.DoubleSide }), KN);
konf.castShadow = konf.receiveShadow = true; konf.frustumCulled = false; konf.visible = false; scen.add(konf);
{
    let s = 99; const sl = () => { s = (s * 1664525 + 1013904223) >>> 0; return s / 4294967296; };
    const farg = [srgb(1, .82, .1), srgb(1, .82, .1), srgb(.10, .55, .32), srgb(.96, .96, .93)];
    for (let i = 0; i < KN; i++) {
        const sida = i % 2 ? 1 : -1;
        bitar.push({ x: sida * 130, y: 95, vx: -sida * (sl() * 1100 - 260), vy: (sl() - .62) * 760, vz: 260 + 1150 * sl(), k: 1.9 + sl() * 1.1, fall: 62 + sl() * 60,
            a: sl() * 6.28, w: 3 + sl() * 7, axel: new THREE.Vector3(sl() - .5, sl() - .5, sl() - .5).normalize(), sv: 6 + sl() * 12, sf: 1 + sl() * 1.6, sk: .7 + sl() * .7 });
        konf.setColorAt(i, farg[Math.floor(sl() * 4)]);
    }
}
const km = new THREE.Matrix4(), kq = new THREE.Quaternion(), kp = new THREE.Vector3(), ks = new THREE.Vector3(), platt = new THREE.Quaternion();
function konfetti(t) {
    const d = t - M.KONFETTI.start; konf.visible = d > 0; if (d <= 0) return; const fart = d + .07;
    bitar.forEach((b, i) => {
        const e = (1 - Math.exp(-b.k * fart)) / b.k, sv = b.sv * Math.sin(b.a + b.sf * d * 3) * Math.min(1, d);
        kp.set(b.x + b.vx * e + sv, b.y + b.vy * e + sv * .6, b.vz * e - b.fall * d);
        const r = Math.hypot(kp.x, kp.y); if (kp.z < 130 && r < 64) { kp.x *= 64 / (r || 1); kp.y *= 64 / (r || 1); }     // inte genom figuren
        if (kp.z < .5) { kp.z = .5 + i * .0006; kq.copy(platt).setFromAxisAngle(new THREE.Vector3(0, 0, 1), b.a); } else kq.setFromAxisAngle(b.axel, b.a + b.w * d);
        konf.setMatrixAt(i, km.compose(kp, kq, ks.setScalar(b.sk)));
    });
    konf.instanceMatrix.needsUpdate = true;
}

// ── Golvet: svart och blankt, speglar figuren ──
const mal = (w, h, o = {}) => new THREE.WebGLRenderTarget(w, h, { type: THREE.HalfFloatType, ...o });
const spegel = mal(W, H, { samples: 0 }), prov = mal(W, H, { samples: 4 }), summa = mal(W, H, { type: THREE.FloatType, depthBuffer: false });
const golvMat = new THREE.ShaderMaterial({
    uniforms: { s: { value: spegel.texture }, px: { value: new THREE.Vector2(W, H) }, sk: { value: new THREE.Vector2() }, kam: { value: new THREE.Vector3() } },
    vertexShader: 'varying vec3 w;void main(){w=position;gl_Position=projectionMatrix*modelViewMatrix*vec4(position,1.);}',
    fragmentShader: `uniform sampler2D s;uniform vec2 px,sk;uniform vec3 kam;varying vec3 w;
    float br(vec2 p){return fract(sin(dot(p,vec2(12.9898,78.233)))*43758.5453);}
    void main(){vec2 u=gl_FragCoord.xy/px;u.x=1.-u.x;float a=6.2832*br(gl_FragCoord.xy);vec2 o=mat2(cos(a),sin(a),-sin(a),cos(a))*sk;
      float av=clamp((-w.y-40.)/140.,0.,1.);vec3 c=texture2D(s,u+o*vec2(px.y/px.x,1.)*(.0015+.010*av)).rgb;
      float cs=normalize(kam-w).z,f=.05+.75*pow(1.-cs,5.);gl_FragColor=vec4(c*f*mix(1.,.55,av),1.);}` });
const golv = new THREE.Mesh(new THREE.PlaneGeometry(6000, 6000), golvMat); golv.position.z = -.05; golv.frustumCulled = false; scen.add(golv);

// ── Kameran ──
const kam = new THREE.PerspectiveCamera(), skam = new THREE.PerspectiveCamera(); kam.up.set(0, 0, 1);
kam.matrixAutoUpdate = skam.matrixAutoUpdate = true;
function projektion(c, lins, skiftX, skiftY, jx, jy) {
    const n = 5, f = 9000, w = 36 / lins * n, h = w * H / W, cx = (skiftX + jx / W) * w, cy = (skiftY + jy / H) * h;
    c.projectionMatrix.makePerspective(cx - w / 2, cx + w / 2, cy + h / 2, cy - h / 2, n, f); c.projectionMatrixInverse.copy(c.projectionMatrix).invert();
}
const blanda = (a, b, k) => new THREE.Vector3(...a).lerp(new THREE.Vector3(...b), k);
function stallKamera(t, i) {
    let k = 0; while (k + 1 < M.TAGNINGAR.length && M.TAGNINGAR[k + 1].start <= t + 1e-6) k++;
    let T = M.TAGNINGAR[k]; const S = STA ? M.STAENDE[T.namn] || M.STAENDE.std : null, ner = S ? S.ner : 0, lins = T.lins * (S ? S.zoom : 1); if (S) T = { ...T, skift: 0 };
    const slut = M.TAGNINGAR[k + 1]?.start ?? M.LANGD_S;
    const tt = Math.min(t + (i + .5) / PROV * .5 / M.FPS, slut), e = Math.sin((tt - T.start) / (slut - T.start) * Math.PI / 2);
    const pos = blanda(T.fran[0], T.till[0], e), sikte = blanda(T.fran[1], T.till[1], e);
    kam.position.copy(pos); kam.lookAt(sikte); kam.updateMatrixWorld();
    const r = T.lins / (2 * T.bland) * Math.sqrt(halton(i + 1, 2)), v = 6.2832 * halton(i + 1, 3), e0 = new THREE.Vector3(), e1 = new THREE.Vector3(), e2 = new THREE.Vector3();
    kam.matrixWorld.extractBasis(e0, e1, e2); pos.addScaledVector(e0, r * Math.cos(v)).addScaledVector(e1, r * Math.sin(v));
    kam.position.copy(pos); kam.lookAt(sikte); kam.updateMatrixWorld();
    const jx = halton(i + 1, 5) - .5, jy = halton(i + 1, 7) - .5; projektion(kam, lins, T.skift || 0, ner, jx, jy);
    // Spegelkameran under golvet. Bilden blir spegelvänd i sidled; golvet vänder den rätt.
    skam.position.set(pos.x, pos.y, -pos.z); skam.up.set(0, 0, -1); skam.up.set(-e1.x, -e1.y, e1.z).negate();
    kam.matrixWorld.extractBasis(e0, e1, e2);
    const m = new THREE.Matrix4().makeBasis(new THREE.Vector3(-e0.x, -e0.y, e0.z), new THREE.Vector3(e1.x, e1.y, -e1.z), new THREE.Vector3(e2.x, e2.y, -e2.z)); m.setPosition(pos.x, pos.y, -pos.z);
    m.decompose(skam.position, skam.quaternion, skam.scale); skam.updateMatrixWorld(); projektion(skam, lins, -(T.skift || 0), ner, -jx, jy);
    golvMat.uniforms.kam.value.copy(pos); const sr = Math.sqrt(halton(i + 1, 11)), sv = 6.2832 * halton(i + 1, 13); golvMat.uniforms.sk.value.set(sr * Math.cos(sv), sr * Math.sin(sv));
}

// ── Efterarbete: summera proven, sken runt det ljusa, AgX ──
const hel = new THREE.Mesh(new THREE.PlaneGeometry(2, 2)); hel.frustumCulled = false; const fsc = new THREE.Scene(); fsc.add(hel); const oc = new THREE.OrthographicCamera(-1, 1, 1, -1, 0, 1);
const vs = 'varying vec2 u;void main(){u=uv;gl_Position=vec4(position.xy,0.,1.);}';
const sh = (uniforms, fragmentShader, o = {}) => new THREE.ShaderMaterial({ uniforms, vertexShader: vs, fragmentShader, depthTest: false, depthWrite: false, ...o });
const addMat = sh({ a: { value: prov.texture }, k: { value: 1 / PROV } }, 'uniform sampler2D a;uniform float k;varying vec2 u;void main(){gl_FragColor=vec4(min(texture2D(a,u).rgb,vec3(20.))*k,1.);}', { blending: THREE.CustomBlending, blendSrc: THREE.OneFactor, blendDst: THREE.OneFactor, blendEquation: THREE.AddEquation });
const B = [4, 8, 16].map(d => [mal(W / d | 0, H / d | 0), mal(W / d | 0, H / d | 0)]);
const ljusMat = sh({ a: { value: null } }, 'uniform sampler2D a;varying vec2 u;void main(){vec3 c=texture2D(a,u).rgb;float l=max(c.r,max(c.g,c.b));gl_FragColor=vec4(c*smoothstep(.75,1.5,l),1.);}');
const sudd = sh({ a: { value: null }, d: { value: new THREE.Vector2() } }, 'uniform sampler2D a;uniform vec2 d;varying vec2 u;void main(){vec3 c=vec3(0.);float s=0.;for(int i=-10;i<=10;i++){float x=float(i),w=exp(-x*x/40.);c+=texture2D(a,u+d*x).rgb*w;s+=w;}gl_FragColor=vec4(c/s,1.);}');
const slutMat = sh({ a: { value: summa.texture }, b0: { value: B[0][0].texture }, b1: { value: B[1][0].texture }, b2: { value: B[2][0].texture } },
    `uniform sampler2D a,b0,b1,b2;varying vec2 u;void main(){vec3 c=texture2D(a,u).rgb+texture2D(b0,u).rgb*.10+texture2D(b1,u).rgb*.10+texture2D(b2,u).rgb*.12;
     gl_FragColor=vec4(c,1.);
     #include <tonemapping_fragment>
     vec3 g=clamp(gl_FragColor.rgb,0.,1.);g=pow(g,vec3(1./2.2));g=mix(g,g*g*(3.-2.*g),.55);float l=dot(g,vec3(.2126,.7152,.0722));g=mix(vec3(l),g,1.22);gl_FragColor=vec4(clamp(g,0.,1.),1.);}`);
function pass(m, t) { hel.material = m; R.setRenderTarget(t); R.render(fsc, oc); }

// Stående: centrerad text ovanför figuren, innanför apparnas egna knappar och rubriker.
function textStaende(s, stil) {
    g2.textAlign = 'center'; const x = W / 2;
    if (stil === 'logga') {
        g2.textAlign = 'left'; g2.font = `700 ${W * .15}px Antonio`; const w1 = g2.measureText('HEJA').width, w2 = g2.measureText('KLACK').width, x0 = x - (w1 + w2) / 2, y = H * .2;
        g2.fillStyle = '#fff'; g2.fillText('HEJA', x0, y); g2.fillStyle = '#F8D12B'; g2.fillText('KLACK', x0 + w1, y); g2.fillRect(x0, y + W * .024, w1 + w2, W * .0115);
    } else {
        const [z, yy, v, c] = { under: [.043, .243, 600, '#fff'], rad: [.078, .19, 600, '#fff'], mal: [.17, .2, 600, '#f8d12b'] }[stil];
        g2.font = `${v} ${W * z}px Barlow`; g2.fillStyle = c; g2.fillText(s, x, H * yy);
    }
    g2.textAlign = 'left';
}
const ut = document.createElement('canvas'); ut.width = W; ut.height = H; document.body.append(ut); const g2 = ut.getContext('2d');
function text(t) {
    for (const [a, b, s, stil] of M.TEXTER) {
        if (t < a || t > b) continue;
        const f = { logga: .6, under: .6, rad: .45, mal: .15 }[stil], al = Math.max(0, Math.min(1, (t - a) / f, (b - t) / f));
        g2.globalAlpha = al; g2.shadowColor = 'rgba(0,0,0,.55)'; g2.shadowOffsetY = 2; g2.shadowBlur = 0; g2.textBaseline = 'alphabetic'; const x = W * .08;
        if (STA) textStaende(s, stil);
        else if (stil === 'logga') {                     // samma bygge som LövGlöds logotyp: vitt, gult, streck
            g2.font = `700 ${H * .078}px Antonio`; const y = H * .485, w1 = g2.measureText('HEJA').width, w2 = g2.measureText('KLACK').width;
            g2.fillStyle = '#fff'; g2.fillText('HEJA', x, y); g2.fillStyle = '#F8D12B'; g2.fillText('KLACK', x + w1, y); g2.fillRect(x, y + H * .0125, w1 + w2, H * .006);
        } else {
            const [z, yy, v, c] = { under: [.030, .556, 400, '#fff'], rad: [.066, .475, 600, '#fff'], mal: [.11, .485, 600, '#f8d12b'] }[stil];
            g2.font = `${v} ${H * z}px Barlow`; g2.fillStyle = c; g2.fillText(s, x + (stil === 'under' ? H * .004 : 0), H * yy);
        }
        g2.globalAlpha = 1;
    }
    g2.shadowColor = 'transparent';
    const m = Math.min(t / M.TONA_IN_S, (M.LANGD_S - t) / M.TONA_UT_S, 1); if (m < 1) { g2.fillStyle = `rgba(0,0,0,${1 - Math.max(0, m)})`; g2.fillRect(0, 0, W, H); }
}

function ruta(n) {
    const t = n / M.FPS; ansikte(t); ritaSkarm(t);
    R.toneMapping = THREE.NoToneMapping; R.setRenderTarget(summa); R.setClearColor(0, 1); R.clear();
    for (let i = 0; i < PROV; i++) {
        LAMPOR.forEach((L, j) => { const a = halton(i + 1 + j * 5, 2) - .5, b = halton(i + 1 + j * 5, 3) - .5;
            L.l.position.copy(L.p).addScaledVector(L.h, a * L.bredd).addScaledVector(L.u, b * L.hojd); L.l.intensity = L.styrka * kurva(L.sida === 'fyll' ? M.FYLL : M.KANT, t); });
        stallKamera(t, i); konfetti(t + (i + .5) / PROV * .5 / M.FPS); R.shadowMap.needsUpdate = true;
        golv.visible = false; R.setRenderTarget(spegel); R.clear(); R.render(scen, skam);
        golv.visible = true; R.setRenderTarget(prov); R.clear(); R.render(scen, kam);
        R.autoClear = false; pass(addMat, summa); R.autoClear = true;
    }
    let kalla = summa.texture;
    B.forEach(([x, y], i) => { if (i === 0) { ljusMat.uniforms.a.value = kalla; pass(ljusMat, x); } else { sudd.uniforms.a.value = kalla; sudd.uniforms.d.value.set(0, 0); pass(sudd, x); }
        for (let k = 0; k < 2; k++) { sudd.uniforms.a.value = x.texture; sudd.uniforms.d.value.set(1 / x.width, 0); pass(sudd, y); sudd.uniforms.a.value = y.texture; sudd.uniforms.d.value.set(0, 1 / x.height); pass(sudd, x); } kalla = x.texture; });
    R.toneMapping = THREE.AgXToneMapping; R.toneMappingExposure = 1.0; pass(slutMat, null);
    g2.drawImage(R.domElement, 0, 0); text(t);
}

R.autoClear = true;
await Promise.all([del('figure'), del('cap'), document.fonts.load('700 20px Antonio'), document.fonts.load('500 20px Antonio'), document.fonts.load('400 20px Barlow'), document.fonts.load('600 20px Barlow')]);
slutMat.toneMapped = true;
log('redo ' + R.getContext().getParameter(R.getContext().VERSION));
const lista = await (await fetch('/rutor')).json(); let t0 = performance.now(), gjorda = 0;
for (const n of lista) {
    ruta(n); const b = await new Promise(r => ut.toBlob(r, 'image/jpeg', .95)); await fetch(`/ruta/${n}`, { method: 'POST', body: b });
    if (++gjorda % 60 === 0) log(`${gjorda}/${lista.length}, ${((performance.now() - t0) / gjorda).toFixed(0)} ms/ruta`);
}
log('klar'); fetch('/klar', { method: 'POST' });
