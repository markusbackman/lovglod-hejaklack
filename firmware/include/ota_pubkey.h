#pragma once

// Publik nyckel för OTA-signaturkontroll. Genererad av
// tools/generate-ota-key.sh — redigera inte för hand.
//
// Den här filen SKA ligga i repot. En publik nyckel är publik; det är den
// privata motsvarigheten (ota_signing_key.pem, .gitignore:ad och lagrad som
// GitHub-secret OTA_SIGNING_KEY) som är hemligheten.
//
// Enheten vägrar installera firmware som inte är signerad med motsvarande
// privata nyckel. Saknas eller går nyckeln inte att tolka stängs self-update
// av helt — den faller aldrig tillbaka på att installera osignerat.
//
// Array och inte #define: ett makro slutar vid radslutet, så ett flerradigt
// raw-string-literal går inte att stoppa in i ett. Headern inkluderas bara av
// updater.cpp, så den interna länkningen kostar ingenting.
static const char OTA_PUBLIC_KEY_PEM[] = R"PEM(
-----BEGIN PUBLIC KEY-----
MIIBIjANBgkqhkiG9w0BAQEFAAOCAQ8AMIIBCgKCAQEAo8mTCd2A7qeOOvYpNuTR
ScKLiK0ziXEdL14Bae9AH3WwhRNcYPOU8MO5H3HuCoVBw8Iua19P7gEHRCfJ3Phc
NafLTNzhUAg+/oR36nJZw7rc8yR6TopwBezMkoX7y9rFjucpl17EPGkdcoNkCdJx
y9yj6OKJVMbybWzlEQFFPBrKZsGgssjkbiBg+xDyccNsft5pdQtKFrundhANX4QW
ftrwzg6WEjkh5MKAb3MLInhNfoI6k6cani4SZExdE9qCZuSCCUMV9TFYyrQ0PU1A
wS2hwApC8cZz0s1nFxT56S4vDqNV9XN3QIxMasPeU7RyM+Bxt+g4ZokP1djw+b/Q
dwIDAQAB
-----END PUBLIC KEY-----
)PEM";
