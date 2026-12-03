/*
 * Wi-Fi et serveur web. Eteint au demarrage. Deux modes :
 *   AP  : l'interrupteur cree son reseau (telephone) ;
 *   BOX : il rejoint le Wi-Fi de la maison (PC fixe, meme en Ethernet). La page
 *         demande alors le code affiche a l'ecran ; sans lui, STOP seulement.
 *
 * Tout tourne sur le coeur 0 ; l'interface ne fait que deposer des demandes,
 * traitees uniquement bobines desarmees (ecritures en flash).
 */

#pragma once

#include <stdint.h>

class Net
{
public:
    enum State : uint8_t { OFF, STARTING, ON, STOPPING, FAILED };
    enum Mode  : uint8_t { AP, BOX };
    enum Scan  : uint8_t { IDLE, SCANNING, DONE };
    static constexpr const char* SSID = "THUNDER-LINK";
    static constexpr uint32_t MAX_SCAN = 12;

    static void begin();
    static void requestOn();
    static void requestOff();
    static void requestNewPassword();
    static void requestMode(Mode m);
    static void requestScan();                              // Wi-Fi eteint
    static void requestBox(const char* ssid, const char* pass); // passe en mode BOX

    static State state();
    static Mode  mode();
    static const char* password();  // code : reseau en mode AP, page en mode BOX
    static bool hasBox();
    static const char* network();   // nom du reseau actuel, "" si aucune box
    static const char* address();   // "http://..." ou "-"
    static uint32_t clients();

    static Scan scan();
    static uint32_t scanCount();
    static const char* scanName(uint32_t i);
    static bool scanSecure(uint32_t i);
    static int  scanLevel(uint32_t i); // dBm
};
