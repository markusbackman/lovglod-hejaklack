// Renders the face on a desktop, through the exact raster/face code the
// firmware runs, so expressions can be compared with the browser gallery
// (../face/gallery.html) without a board on the desk.
//
//   tools/host_render.sh            → build/host/*.ppm + build/host/sheet.png
//
// The scene list mirrors SCENES in ../face/js/gallery.js.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <vector>
#include <string>
#include "board.h"
#include "face.h"
#include "raster.h"

static time_t at(int y, int mo, int d, int h, int mi = 0) {
    struct tm t = {};
    t.tm_year = y - 1900; t.tm_mon = mo - 1; t.tm_mday = d; t.tm_hour = h; t.tm_min = mi; t.tm_isdst = -1;
    return mktime(&t);
}

struct Scene {
    std::string name;
    void (*setup)(Face &);
    float secs;
};

static time_t T;
static void base(Face &f) {
    World &w = f.world;
    w = World();
    w.net = Net::Ok;
    w.now = T;
    w.last = {true, "SAIK", false, 4, 2, T - 86400, true, false, false};
    w.next = {true, "LHF", true, T + 50 * 3600};
    w.table = {true, 3, 14, 24, 12};
}
static Live live(int us = 1, int them = 1, int period = 2, int clock = 600,
                 LiveState st = LiveState::Ongoing, Manpower pp = Manpower::Even) {
    Live L;
    L.valid = true; strcpy(L.opp, "LHF"); L.home = true;
    L.us = us; L.them = them; L.period = period; L.clock = clock; L.state = st; L.pp = pp;
    return L;
}

int main(int argc, char **argv) {
    setenv("TZ", "CET-1CEST,M3.5.0,M10.5.0/3", 1);
    tzset();
    T = at(2026, 10, 7, 18);
    const char *outDir = argc > 1 ? argv[1] : "build/host";
    const char *theme = argc > 2 ? argv[2] : "klassisk";

    std::vector<Scene> scenes = {
        {"vardag", [](Face &f) { base(f); f.world.last.won = false; f.world.last.when = T - 3 * 86400; }, 1},
        {"vann-senast", [](Face &f) { base(f); }, 1},
        {"forlorade", [](Face &f) { base(f); f.world.last = {true, "SAIK", false, 1, 3, T - 3600, false}; }, 1},
        {"somnig", [](Face &f) { base(f); f.world.now = at(2026, 10, 7, 23); f.world.sleepFrom = 24; f.world.last.won = false; f.world.last.when = T - 5 * 86400; }, 1},
        {"sover", [](Face &f) { base(f); f.world.now = at(2026, 10, 8, 2); }, 1},
        {"matchdag", [](Face &f) { base(f); f.world.now = at(2026, 10, 7, 15); f.world.next.start = at(2026, 10, 7, 19); }, 1},
        {"intag", [](Face &f) { base(f); f.world.next.start = T + 180; }, 1},
        {"match", [](Face &f) { base(f); f.world.live = live(); }, 1},
        {"leder", [](Face &f) { base(f); f.world.live = live(2, 1); }, 1},
        {"under", [](Face &f) { base(f); f.world.live = live(1, 2); }, 1},
        {"slutspurt", [](Face &f) { base(f); f.world.live = live(1, 1, 3, 1080); }, 1},
        {"powerplay", [](Face &f) { base(f); f.world.live = live(1, 1, 2, 600, LiveState::Ongoing, Manpower::Us); }, 1},
        {"boxplay", [](Face &f) { base(f); f.world.live = live(1, 1, 2, 600, LiveState::Ongoing, Manpower::Them); }, 1},
        {"paus", [](Face &f) { base(f); f.world.live = live(1, 1, 2, 1200, LiveState::Intermission); }, 1},
        {"overtid", [](Face &f) { base(f); f.world.live = live(1, 1, 4, 100, LiveState::Overtime); }, 1},
        {"straffar", [](Face &f) { base(f); f.world.live = live(1, 1, 5, 0, LiveState::Shootout); }, 1},
        {"skott-loven", [](Face &f) { base(f); f.world.live = live(); f.event(Ev::ShotUs); }, 0.9f},
        {"skott-mot", [](Face &f) { base(f); f.world.live = live(); f.event(Ev::ShotThem); }, 1.2f},
        {"mal-ogonblick", [](Face &f) { base(f); f.world.live = live(2, 1); f.event(Ev::GoalUs, 0.5f); }, 0.5f},
        {"mal-jubel", [](Face &f) { base(f); f.world.live = live(2, 1); f.event(Ev::GoalUs, 0.5f); }, 2.5f},
        {"mal-avgorande", [](Face &f) { base(f); f.world.live = live(2, 1, 3, 1150); f.event(Ev::GoalUs, 1); }, 3},
        {"motstandarmal", [](Face &f) { base(f); f.world.live = live(1, 2); f.event(Ev::GoalThem); }, 3},
        {"utvisning-loven", [](Face &f) { base(f); f.world.live = live(1, 1, 2, 600, LiveState::Ongoing, Manpower::Them); f.event(Ev::PenaltyUs); }, 1},
        {"segerdans", [](Face &f) { base(f); f.world.live = live(3, 2, 3, 1200, LiveState::Decided); }, 5},
        {"forlust", [](Face &f) { base(f); f.world.live = live(1, 3, 3, 1200, LiveState::Decided); }, 8},
        {"kram", [](Face &f) { base(f); f.event(Ev::LongPress); }, 1.2f},
        {"lyft", [](Face &f) { base(f); f.event(Ev::Lift); }, 0.4f},
        {"skakad", [](Face &f) { base(f); f.event(Ev::Shake); }, 1},
        {"kort-live", [](Face &f) { base(f); f.world.live = live(2, 1, 2, 754, LiveState::Ongoing, Manpower::Us); f.event(Ev::Tap); }, 1.5f},
        {"kort-senast", [](Face &f) { base(f); f.event(Ev::Tap); }, 1.5f},
        {"kort-nasta", [](Face &f) { base(f); f.event(Ev::Tap); f.update(1.0f); f.event(Ev::Tap); }, 1.5f},
        {"kort-tabell", [](Face &f) { base(f); f.event(Ev::Tap); f.update(1.0f); f.event(Ev::Tap); f.update(0.5f); f.event(Ev::Tap); }, 1.5f},
        // moments, the way to puck drop and the calendar (life.js)
        {"ler", [](Face &f) { base(f); f.event(Ev::Smile); }, 1.6f},
        {"blinkar", [](Face &f) { base(f); f.event(Ev::Wink); }, 0.8f},
        {"pucken", [](Face &f) { base(f); f.event(Ev::Puck); }, 2.6f},
        {"lovet", [](Face &f) { base(f); f.event(Ev::Leaf); }, 4.6f},
        {"snoflinga", [](Face &f) { base(f); f.event(Ev::Snow); }, 3.4f},
        {"nynnar", [](Face &f) { base(f); f.event(Ev::Hum); }, 2.5f},
        {"fika", [](Face &f) { base(f); f.event(Ev::Fika); }, 2.2f},
        {"drommer", [](Face &f) { base(f); f.event(Ev::Dream); }, 3},
        {"tittut", [](Face &f) { base(f); f.event(Ev::Peek); }, 2.6f},
        {"heja-loven", [](Face &f) { base(f); f.event(Ev::Scarf); }, 2.3f},
        {"sm-guldet", [](Face &f) { base(f); f.event(Ev::Cup); }, 3.5f},
        {"berattar", [](Face &f) { base(f); f.event(Ev::Retell); }, 2},
        {"alskar-loven", [](Face &f) { base(f); f.event(Ev::Love); }, 2.5f},
        {"god-morgon", [](Face &f) { base(f); f.event(Ev::Morning); }, 4.5f},
        {"hej", [](Face &f) { base(f); f.event(Ev::Hello); }, 1.5f},
        {"laktaren-4h", [](Face &f) { base(f); f.world.next.start = T + 4 * 3600; }, 1},
        {"uppvarmning", [](Face &f) { base(f); f.world.next.start = T + 540; }, 2},
        {"har-kommer-loven", [](Face &f) { base(f); f.world.next.start = T + 140; f.event(Ev::WalkonIn); }, 1.8f},
        {"sista-tio", [](Face &f) { base(f); f.world.next.start = T + 7; }, 4},
        {"slutspurt-leder", [](Face &f) { base(f); f.world.live = live(2, 1, 3, 1150); }, 2},
        {"slutspurt-under", [](Face &f) { base(f); f.world.live = live(1, 2, 3, 1150); }, 2},
        {"avtjanad", [](Face &f) { base(f); f.world.live = live(); f.event(Ev::PenaltyKilled); }, 2},
        {"overtid-start", [](Face &f) { base(f); f.world.live = live(1, 1, 4, 0, LiveState::Overtime); }, 2.2f},
        {"vagar-inte", [](Face &f) { base(f); f.world.live = live(1, 1, 4, 100, LiveState::Overtime); f.event(Ev::CantLook); }, 2.45f},
        {"vantarna", [](Face &f) { base(f); f.world.live = live(1, 1, 4, 100, LiveState::Overtime); f.event(Ev::Nails); }, 2},
        {"snalla", [](Face &f) { base(f); f.world.live = live(1, 1, 4, 100, LiveState::Overtime); f.event(Ev::Hope); }, 2},
        {"overtidsmal", [](Face &f) { base(f); f.world.live = live(2, 1, 4, 100, LiveState::Overtime); f.update(0.01f); f.event(Ev::GoalUs, 1); }, 4.3f},
        {"overtidsforlust", [](Face &f) { base(f); f.world.live = live(1, 2, 4, 100, LiveState::Overtime); f.update(0.01f); f.world.live.state = LiveState::Decided; f.update(0.01f); f.event(Ev::FinalLoss); }, 4},
        {"straffar-start", [](Face &f) { base(f); f.world.live = live(1, 1, 5, 0, LiveState::Shootout); }, 4},
        {"straff-raddad", [](Face &f) { base(f); f.world.live = live(1, 1, 5, 0, LiveState::Shootout); f.event(Ev::ShootoutStart); f.update(0.01f); f.event(Ev::ShotThem); }, 2.9f},
        {"straff-mal", [](Face &f) { base(f); f.world.live = live(1, 1, 5, 0, LiveState::Shootout); f.update(0.01f); f.event(Ev::GoalUs); }, 1.6f},
        {"straffar-stallning", [](Face &f) { base(f); f.world.live = live(1, 1, 5, 0, LiveState::Shootout); f.update(0.01f); f.event(Ev::GoalUs); f.event(Ev::ShotThem); }, 6.5f},
        {"straffvinst", [](Face &f) { base(f); f.world.live = live(2, 1, 5, 0, LiveState::Shootout); f.update(0.01f); f.world.live.state = LiveState::Decided; f.update(0.01f); f.event(Ev::FinalWin); }, 5},
        {"klattrar", [](Face &f) { base(f); f.event(Ev::RankUp); }, 2},
        {"tappar", [](Face &f) { base(f); f.event(Ev::RankDown); }, 2},
        {"lucia", [](Face &f) { base(f); f.world.now = at(2026, 12, 13, 9); f.world.next.valid = false; }, 2},
        {"jul", [](Face &f) { base(f); f.world.now = at(2026, 12, 24, 15); f.world.next.valid = false; }, 2},
        {"nyar-nedrakning", [](Face &f) { base(f); f.world.now = at(2026, 12, 31, 23, 59) + 54; f.world.next.valid = false; }, 2},
        {"nyar", [](Face &f) { base(f); f.world.now = at(2027, 1, 1, 0) + 30; f.world.next.valid = false; }, 3},
        {"wifi-svarar-inte", [](Face &f) { base(f); f.world.net = Net::PortalRetry; }, 1},
        {"forsta-starten", [](Face &f) { base(f); f.world.net = Net::Portal; f.event(Ev::Welcome); }, 2.5f},
        {"setup", [](Face &f) { base(f); f.world.net = Net::Portal; }, 1},
        {"uppdaterar", [](Face &f) { base(f); f.world.net = Net::Updating; f.world.updateProgress = 0.62f; }, 1},
    };

    Raster r;
    r.begin(DISP_W, DISP_H);
    std::vector<uint16_t> band(DISP_W * BAND_LINES);
    std::vector<uint8_t> img(DISP_W * DISP_H * 3);

    for (const Scene &sc : scenes) {
        Face f;
        if (const Theme *t = findTheme(theme)) f.colors = t->c;
        sc.setup(f);
        // no stray blinks in the stills: step past the first one and keep
        // stepping at 60 Hz like the gallery does
        for (float s = 0; s < sc.secs; s += 1.0f / 60) f.update(1.0f / 60);
        f.render(r);
        for (int y = 0; y < DISP_H; y += BAND_LINES) {
            const int lines = std::min(BAND_LINES, DISP_H - y);
            r.renderBand(y, lines, band.data(), false);
            for (int i = 0; i < DISP_W * lines; i++) {
                const uint16_t be = band[i];
                const uint16_t v = (uint16_t)((be >> 8) | (be << 8));
                uint8_t *p = &img[((y * DISP_W) + i) * 3];
                p[0] = (uint8_t)(((v >> 11) & 0x1F) * 255 / 31);
                p[1] = (uint8_t)(((v >> 5) & 0x3F) * 255 / 63);
                p[2] = (uint8_t)((v & 0x1F) * 255 / 31);
            }
        }
        const std::string path = std::string(outDir) + "/" + sc.name + ".ppm";
        FILE *fp = fopen(path.c_str(), "wb");
        if (!fp) { perror(path.c_str()); return 1; }
        fprintf(fp, "P6\n%d %d\n255\n", DISP_W, DISP_H);
        fwrite(img.data(), 1, img.size(), fp);
        fclose(fp);
        printf("%-18s mood=%-12s cmds=%u%s\n", sc.name.c_str(), moodKey(f.mood()), r.lastCmds(),
               r.overflowed() ? "  OVERFLOW" : "");
    }
    return 0;
}
