#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>

struct NextGame {
    bool    valid    = false;
    String  uuid;
    String  homeCode;
    String  awayCode;
    time_t  startUtc = 0;      // nedsläpp, UTC epoch
    bool    homeIsUs = false;
};

struct LiveScore {
    bool valid = false;
    int  home  = -1;
    int  away  = -1;
};

// Senast spelade matchen. Att den alls dyker upp i played-games betyder att den
// är slut — SHL har ingen "matchen tog slut"-händelse, och matchfönstret i
// main.cpp är bara en timer på fyra timmar efter nedsläpp.
struct LastResult {
    bool   valid        = false;
    bool   won          = false;   // Björklöven vann
    time_t startUtc     = 0;       // nedsläpp, används som matchens identitet
    String summary;
    // Hejaklack: det senaste-kortet behöver hela resultatet.
    String opp;                    // motståndarens lagkod
    bool   home         = false;   // Björklöven spelade hemma
    int    us           = 0;
    int    them         = 0;
    bool   overtime     = false;
    bool   shootout     = false;
};

// Tabellen (statistics-v2/league-standings). Hejaklack.
struct Standing {
    bool    valid  = false;
    uint8_t rank   = 0;
    uint8_t teams  = 0;
    uint8_t played = 0;
    int16_t points = 0;
    int16_t diff   = 0;
    String  zone;                  // "Playoff", "Playin", "MissedPlayoff", "QualificationDown"
};

// En händelse ur strömmen som ansiktet reagerar på direkt (mål tas ur
// ställningen, se main.cpp). Hejaklack.
enum class LiveEventType : uint8_t { Shot, Penalty, Period };
struct LiveEvent {
    LiveEventType type;
    bool          us;              // Björklöven (skott/utvisning)
    uint32_t      rxMs;
};

// Matchläget ur live-strömmen, utöver ställningen. Allt är det senast
// rapporterade — lampan gissar aldrig framåt. Se "Matchljus" i config.h för
// hur ofta och hur sent det kommer.
enum class GameState : uint8_t { Unknown, Ongoing, Intermission, Overtime, Shootout, Decided };

struct LiveInfo {
    GameState state     = GameState::Unknown;
    GameState prevState = GameState::Unknown;
    uint32_t  stateRxMs = 0;       // millis() när state kom
    uint8_t   period    = 0;       // 1–3, 4 = övertid, 5 = straffar
    uint16_t  elapsedS  = 0;       // speltid i perioden enligt senaste klockramen
    bool      hasClock  = false;
    uint32_t  clockRxMs = 0;       // millis() när klockan senast flyttade sig framåt
};

// Matchsekunder från nedsläpp: (period − 1) × 1200 + speltid i perioden.
inline uint16_t matchSeconds(uint8_t period, uint16_t elapsedS) {
    return period ? (uint16_t)((period - 1) * 1200 + elapsedS) : 0;
}

// En utvisning som ger numerärt underläge. Strömmen säger aldrig när en
// utvisning tar slut, bara när den började och hur lång den är. Slutet räknas
// fram ur matchklockan — se "Numerär" i config.h.
struct Penalty {
    int16_t  eventId   = -1;
    bool     us        = false;    // Björklöven är utvisat
    bool     cancelled = false;    // kvittning: lika lång utvisning på båda lagen samtidigt
    uint16_t startAbs  = 0;        // matchsekunder när den började räknas
    uint16_t endAbs    = 0;        // matchsekunder när den går ut
    uint32_t rxMs      = 0;        // millis() när den kom
    uint32_t doneMs    = 0;        // millis() när vi visste att den var slut, 0 = pågår
};

namespace Shl {

// ── Pollning (HTTPS GET mot www.shl.se) ────────────────────────────────────
// Nästa match i spelschemat. Returnerar false vid nätverks-/parsfel.
bool fetchNextGame(NextGame &out);

// Senast spelade matchen. Returnerar false vid nätverks-/parsfel.
bool fetchLastResult(LastResult &out);

// Matchen som pågår just nu, från klubbsajten. En match som startat finns
// varken i upcoming-games eller played-games, så det här är enda vägen för en
// lampa som startar mitt i en match. Returnerar false när ingen match pågår,
// utan att sätta lastError() — det är inget fel.
bool fetchOngoingGame(NextGame &out);

// Tabellplacering för Björklöven. Returnerar false vid nätverks-/parsfel.
bool fetchStanding(Standing &out);

// Nästa händelse ur strömmen sedan förra anropet. Sant om en fanns.
bool popEvent(LiveEvent &out);

// Reservväg under pågående match om SSE-strömmen inte ger något.
bool pollLiveScore(const String &gameUuid, LiveScore &out);

// ── Live-ström (Server-Sent Events mot game-broadcaster.s8y.se) ────────────
void sseStart(const String &gameUuid, time_t startUtc);
void sseStop();
bool sseConnected();

// Anropas varje varv i loop(). Returnerar true när en ny ställning lästs in.
bool ssePump(LiveScore &out);

// Matchläget enligt strömmen. Nollställs när strömmen startas för en ny match.
const LiveInfo &liveInfo();

// En ram utifrån, i samma format som strömmen, genom samma tolkning som
// strömmens ramar: liveState, gameTime och skott. Sant om ramen bar en
// ställning. För uppspelning av inspelade matcher via POST /push.
bool injectFrame(JsonVariantConst frame, LiveScore &out);

// Nollställer matchläget och skotten, som när strömmen startar för en ny match.
void resetLive();

// Utvisningar i den här matchen, även de som gått ut (doneMs ≠ 0).
const Penalty *penalties(uint8_t &count);

// Skott per minut för vardera laget, avklingande som skottrycket.
void shotRates(float &usPerMin, float &themPerMin);

// Skottryck just nu: skott per minut (båda lagen, avklingande) och balansen
// mellan lagen, -1–1 där +1 är att bara Björklöven skjuter.
void shotPressure(float &perMin, float &balance);

// ── Datakälla ──────────────────────────────────────────────────────────────
// Bas-URL:erna lampan hämtar från. Visas på felsökningssidan.
String apiBaseUrl();
String liveBaseUrl();

// ── Felsökning ─────────────────────────────────────────────────────────────
// Senaste råa SSE-ramen (kapad). Visas på enhetens /debug-sida så att
// fältformatet kan verifieras när säsongen väl drar igång.
const String &lastRawFrame();
const String &lastError();

// Räknare för diagnostikloggen.
uint32_t sseFrames();
uint32_t sseReconnects();
uint32_t httpErrors();      // misslyckade GET mot SHL sedan start
uint32_t sseComments();
uint32_t sseSilentMs();

}  // namespace Shl
