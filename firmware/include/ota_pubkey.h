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
MIIBIjANBgkqhkiG9w0BAQEFAAOCAQ8AMIIBCgKCAQEAwFszAitsEJSXmRz6yCw0
6U6wduHvR7Ao78LrhZTKXcwUCb0Cfo4d2rTWNt4H78wuL7AyY3CMeVxzdVg132gp
VEA+MPZgYeb2Yoyo43f2lnG1d0H2p7Ex1boF6GDqQlQVB7JTtMLp+ZbkqGevAriv
KIuZ45qGtsyJw1um24whrI9nhOgQ+P9dtUl+YFEjj0pNdDvEvv7nQgZUTzwyYFCx
i0gjIydGHI7f959ldrocdLz1laHJF39sy6K45oyePsgGecyf8R7gRmXJm0BY+5bf
WYLUGpVzCsDg6kXSB/qnucW7//SfchxSmZ4bYmIl8/rnvk+vNdWOfZARerAUxNwP
QQIDAQAB
-----END PUBLIC KEY-----
)PEM";
