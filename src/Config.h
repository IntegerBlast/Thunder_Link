/*
 * Interrupteur V2 - configuration materielle et plafonds absolus.
 */

#pragma once

#include <stdint.h>

// Numero de version : FW_BASE ici, puis le nombre de commits git (src/Version.h,
// ecrit par tools/version.py avant chaque compilation ; "+" : changements non commites).
// L'ecran, la page web, le pont PC et les guides le lisent ainsi.
#define FW_BASE "1.8"
#if __has_include("Version.h")
#include "Version.h"
#endif
#ifndef FW_BUILD
#define FW_BUILD "0"
#endif
#define FW_VERSION FW_BASE "." FW_BUILD
#define SIGNATURE_TEXT "Thunder Link " FW_VERSION " par @CreatyBin"

static constexpr uint32_t COIL_COUNT = 6;

// Chaque sortie : 10 k vers la masse, obligatoire.
static constexpr int8_t PIN_OUTPUTS[COIL_COUNT] = {18, 19, 21, 22, 23, 27};

static constexpr int8_t PIN_NEXTION_RX = 16;
static constexpr int8_t PIN_NEXTION_TX = 17;
static constexpr int8_t PIN_MIDI_RX    = 32;
static constexpr int8_t PIN_MIDI_TX    = 33;
static constexpr int8_t PIN_SD_SCK     = 14;
static constexpr int8_t PIN_SD_MOSI    = 13;
static constexpr int8_t PIN_SD_MISO    = 35;
static constexpr int8_t PIN_SD_CS      =  4;

// Contact normalement ferme vers 3,3 V + 10 k vers la masse. Niveau bas = arret.
static constexpr int8_t PIN_ESTOP      = 34;

// 1 : E-stop physique surveille (contact NF sur PIN_ESTOP). 0 : IGNORE, seulement pour
// des essais sur table sans aucune bobine (l'ecran affiche E-STOP DESACTIVE).
#ifndef ESTOP_FITTED
#define ESTOP_FITTED 1
#endif

/*
 * Plafonds absolus : aucun profil, aucune commande ne peut les depasser.
 * Modifiables uniquement ici.
 */
static constexpr uint32_t HARD_MAX_ONTIME_US  = 1000;
static constexpr uint32_t HARD_MIN_OFFTIME_US = 10;
static constexpr uint32_t HARD_MAX_DUTY_PERM  = 200;   // pour mille
static constexpr uint32_t MIN_ONTIME_US       = 2;     // plus court : supprime

// Delais de surveillance
static constexpr uint32_t ESTOP_DEBOUNCE_MS   = 3;
static constexpr int64_t  SCREEN_TIMEOUT_US   = 750000;
static constexpr int64_t  ENGINE_TIMEOUT_US   = 100000;
