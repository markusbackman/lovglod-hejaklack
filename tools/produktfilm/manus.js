// Manus för Hejaklacks produktfilm. Samma upplägg och samma takter som LövGlöds
// (lovglod/tools/produktfilm/manus.py): 46 s, dropet i Lone Skate Glide på 24,6 s.
//
// Koordinater i mm: x åt höger sett framifrån, y in i bilden, z upp. Origo mitt i
// foten. Skärmens mitt ligger på (0, -21, 84.7), hjälmens topp på z = 127.5.
export const FPS = 30;
export const LANGD_S = 46;
export const MUSIK = { start_s: 98.9 - 24.6, tona_ut_s: 3.0 };
export const TONA_IN_S = 0.3, TONA_UT_S = .8;

// Studioljuset: (sekund, faktor). FYLL visar figuren, KANT ritar konturen.
export const FYLL = [[0,0],[4.6,0],[7.2,1],[24.15,.8],[24.2,0],[24.6,0],[24.75,.45],[38.6,.45],[41.55,.4],[41.6,1.25],[46,1.1]];
export const KANT = [[0,.25],[2.6,.7],[7.6,1],[24.15,.9],[24.2,0],[24.6,0],[24.7,.8],[38.6,.8],[41.55,.7],[41.6,1.8],[43,1.3],[46,1.3]];
// Skärmens bakgrundsljus.
export const SKARM = [[0,0],[.6,0],[1.3,.7],[2.6,1],[24.15,1],[24.2,0],[24.58,0],[24.6,1.25],[28,1.1],[41.55,1],[41.6,1.3],[46,1.15]];

// ── Ansiktet ─────────────────────────────────────────────────────────────────
// Filmen pratar bara med ansiktet genom setWorld() och event(), som firmwaren gör.
// Byt filerna i tillgangar/ansikte mot en nyare version och rendera om, så följer den med.
const dag = (h, m = 0) => new Date(2027, 0, 14, h, m);
const vann = { opp: 'LHF', home: true, us: 4, them: 2, when: new Date(2027, 0, 12, 21), won: true, ot: false };
const nasta = { opp: 'FBK', home: true, start: new Date(2027, 0, 16, 18) };
const live = o => ({ opp: 'FBK', home: true, us: 1, them: 1, period: 2, clock: 600, state: 'ongoing', pp: null, ...o });
export const ANSIKTE = [
    [0,    f => { f.nextMoment = 1e9; f.setWorld({ now: dag(2), last: null, next: nasta, live: null }); }],  // sover under norrsken
    [1.7,  f => { f.setWorld({ now: dag(10) }); f._startAct?.('wake'); }],                                  // vaknar
    [4.6,  f => f.setWorld({ last: vann })],                                                               // glad: vann senast
    [8.6,  f => { f.setWorld({ last: null }); f.event('scarf'); }],                                        // halsduken fram
    [11.6, f => f.event('longPress')],                                                                     // hjärtögon
    [13.6, f => { f.acts = []; f.setWorld({ now: new Date(+dag(19) - 3900), next: { ...nasta, start: dag(19) } }); }], // full läktare, nedräkning
    [16.6, f => { f.setWorld({ live: live({ clock: 0, period: 1, us: 0, them: 0 }) }); f.event('faceoff'); }],
    [18.6, f => { f.setWorld({ live: live() }); f.event('shotUs'); }],
    [20.6, f => f.setWorld({ live: live({ us: 2, them: 2, period: 3, clock: 1130 }) })],                   // nerverna
    [24.6, f => { f.setWorld({ live: live({ us: 3, them: 2, period: 3, clock: 1184 }) }); f.event('goalUs', { weight: 1, us: 3, them: 2 }); }],
    [28.6, f => { f.setWorld({ live: live({ us: 3, them: 2, period: 3, clock: 1200, state: 'decided' }) }); f.goalFlash = null; f.event('finalWin'); }],
    [38.6, f => { f.setWorld({ live: null, last: { ...vann, when: dag(20) }, next: nasta, now: dag(21) }); f.particles = []; f.acts = []; f.event('cup'); }], // lyfter SM-guldet
    [41.6, f => { f.acts = []; f.event('walkonIn'); }],                                                    // finalen: HÄR KOMMER LÖVEN!
];

// ── Kamerorna ────────────────────────────────────────────────────────────────
// fran/till = [kamerans plats, punkten den tittar på]. skift som Blenders shift_x:
// −0,20 lägger figuren i högra tredjedelen så att texten får plats.
const MITT = [0, 0, 62], SKARMEN = [0, -21, 84.7];
export const TAGNINGAR = [
    { namn: 'vakna', start: 0, lins: 100, bland: 11, fran: [[34,-262,92], SKARMEN], till: [[20,-222,89], SKARMEN] },
    { namn: 'kantglid', start: 2.6, lins: 85, bland: 13, fran: [[190,-150,86], [26,-10,88]], till: [[172,-176,118], [22,-10,98]] },
    { namn: 'avslojande', start: 4.6, lins: 70, bland: 8, fran: [[-10,-215,97], [0,-21,88]], till: [[-65,-640,85], MITT] },
    { namn: 'sallskap', start: 8.6, lins: 85, bland: 8, skift: -.24, fran: [[-330,-560,120], MITT], till: [[-200,-690,100], MITT] },
    { namn: 'langtan', start: 13.6, lins: 85, bland: 11, skift: -.25, fran: [[80,-440,96], [0,-21,80]], till: [[62,-405,93], [0,-21,80]] },
    { namn: 'trekvart', start: 16.6, lins: 85, bland: 8, skift: -.20, fran: [[330,-520,100], MITT], till: [[190,-610,88], MITT] },
    { namn: 'uppbyggnad', start: 20.6, lins: 70, bland: 8, skift: -.20, fran: [[150,-500,46], [0,0,62]], till: [[105,-345,66], [0,-10,74]] },
    { namn: 'mal', start: 24.2, lins: 70, bland: 8, fran: [[0,-570,64], [0,0,64]], till: [[0,-548,64], [0,0,64]] },
    { namn: 'inklipp_skarm', start: 27.1, lins: 100, bland: 11, fran: [[-46,-235,98], SKARMEN], till: [[-40,-230,97], SKARMEN] },
    { namn: 'inklipp_golv', start: 27.6, lins: 50, bland: 8, fran: [[-100,-235,9], [0,-10,52]], till: [[-92,-240,9], [0,-10,52]] },
    { namn: 'inklipp_sida', start: 28.1, lins: 85, bland: 8, fran: [[250,-240,92], [8,-10,78]], till: [[246,-250,91], [8,-10,78]] },
    { namn: 'dans_front', start: 28.6, lins: 60, bland: 8, skift: -.20, fran: [[95,-440,76], [0,0,65]], till: [[88,-422,76], [0,0,65]] },
    { namn: 'dans_hog', start: 32.6, lins: 60, bland: 8, skift: -.24, fran: [[140,-400,235], [0,0,62]], till: [[105,-415,225], [0,0,62]] },
    { namn: 'spegling', start: 36.6, lins: 50, bland: 8, fran: [[-75,-300,9], [0,0,52]], till: [[-35,-310,9], [0,0,53]] },
    { namn: 'guldet', start: 38.6, lins: 100, bland: 11, fran: [[-95,-335,92], [0,-21,82]], till: [[-34,-232,88], SKARMEN] },
    { namn: 'final', start: 41.6, lins: 70, bland: 8, skift: -.20, fran: [[190,-560,16], [0,0,72]], till: [[70,-455,44], [0,0,68]] },
];

// ── Texterna ─────────────────────────────────────────────────────────────────
export const TEXTER = [
    [6.0, 8.4, '', 'logga'],
    [9.2, 13.4, 'Håller dig sällskap.', 'rad'],
    [13.9, 16.4, 'Längtar till nästa match.', 'rad'],
    [17.2, 20.4, 'Lever med i matchen.', 'rad'],
    [21.0, 24.0, 'Känner slutminuterna.', 'rad'],
    [24.7, 27.1, 'Mååål!', 'mal'],
    [29.2, 32.4, 'Och när Löven vinner –', 'rad'],
    [33.0, 36.4, 'har du någon att jubla med.', 'rad'],
    [42.2, 46.5, '', 'logga'],
    [42.8, 46.5, 'Klacken från läktaren, hemma hos dig.', 'under'],
];

// ── Stående format (sociala medier, 9:16) ────────────────────────────────────
// Samma tagningar med längre objektiv, figuren i mitten och texten ovanför.
// zoom gånger lins; ner flyttar figuren nedåt, i andelar av bildens höjd.
export const STAENDE = {
    std: { zoom: 1.9, ner: .09 },
    vakna: { zoom: 1.15, ner: 0 }, kantglid: { zoom: 1, ner: 0 }, avslojande: { zoom: 1.75, ner: .06 },
    langtan: { zoom: 1.5, ner: .09 }, uppbyggnad: { zoom: 1.5, ner: .09 }, inklipp_skarm: { zoom: 1.2, ner: 0 },
    inklipp_golv: { zoom: 1.3, ner: 0 }, inklipp_sida: { zoom: 1.3, ner: 0 }, dans_front: { zoom: 1.7, ner: .09 },
    dans_hog: { zoom: 1.7, ner: .09 }, spegling: { zoom: 1.6, ner: .02 }, guldet: { zoom: 1.2, ner: 0 }, final: { zoom: 1.6, ner: .1 },
};

// ── Konfettin i finalen ── två kanoner bakom figuren, på slaget när sista tagningen börjar.
export const KONFETTI = { start: 41.6, antal: 1500 };
