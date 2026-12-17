/*
 * Interface, dans l'esprit de Syntherrupter : grand titre, boutons a contour,
 * curseurs fins a bouton rond, rangee de bobines avec leurs valeurs, barre
 * d'etat. Chaque zone garde une signature de ce qu'elle affiche et n'est
 * redessinee que si elle change.
 */

#pragma once
#include "../player/Player.h"

#include "Screen.h"
#include "../Config.h"
#include "../engine/Engine.h"
#include "../config/Settings.h"
#include "../net/WebBridge.h"

class UI
{
public:
    void begin(Port* port);
    void loop(int64_t nowUS);

    Screen screen;

    struct Rect { int x, y, w, h; bool has(int px, int py) const { return px >= x && px < x + w && py >= y && py < y + h; } };

    enum Page { MENU, TRANSIENT, COILS, LIST, EDIT, KEYS, MIDI, MATRIX, ENVS, ENVEDIT, CHANS, WIFI, SCAN, PLAYER, LETTERS, SONG, MPARAM, TRACKS, SETUP, TRACKCH, THEME, DOC, ENVNEW, OUTPICK, QCW, PAGE_COUNT };
    Page currentPage() const { return page; }
    // Reglages affiches : ceux de la cible.
    const TransientParams& params() const { return target < 0 ? p : q[target]; }
    const TransientParams& params(uint32_t coil) const { return q[coil]; }
    int targetCoil() const { return target; }
    uint32_t noteOntime() const { return note; }
    const MidiConfig& midi() const { return mc; }
    static Rect targetRect();
    static Rect channelsRect();
    static Rect gearRect();       // page MIDI -> ENVELOPPES
    static Rect autoRect();       // ENVELOPPES : instrument AUTO (suit le morceau)
    static Rect knobRect(int k);      // ENVELOPPE : faders Amount, Attack, Decay, Sustain, Release
    static Rect knobValueRect(int k); // sa valeur : toucher = saisie au clavier
    static constexpr int KNOBS = 5;
    static constexpr int FADER_TOP = 240, FADER_BOTTOM = 342; // course du fader (y)
    // Tableau de bord MIDI « pro » : boutons sur la ligne du triangle, fiches basses,
    // fader ONTIME (toutes les bobines) et grille des notes : bobine imposee a chaque note (KeyMap).
    static bool proLayout;
    static constexpr int PRO_TOP = 206, PRO_BOTTOM = 324;
    static Rect proFaderRect(int k);  // 0 : ONTIME
    // Grille : une ligne par note (grave en bas), etendue du morceau en lecture, sinon des notes
    // entendues. A gauche, le nom des do et la colonne des notes (couleur de leur bobine imposee) ;
    // a droite, les notes jouees defilent, de la couleur de la bobine qui les joue.
    // Glisser verticalement : choisir des notes ; puis toucher une fiche de bobine (deja toutes a
    // cette bobine : elles retournent en AUTO).
    static constexpr int ROLL_X = 132, ROLL_Y = 178, ROLL_W = 525, ROLL_H = 206;
    static constexpr int ROLL_LABEL_W = 30, ROLL_STRIP_X = 164, ROLL_STRIP_W = 32, ROLL_GRID_X = 200;
    static constexpr int ROLL_COL_W = 3;  // largeur d'une colonne du defile
    static Rect rollRect() { return {ROLL_X, ROLL_Y, ROLL_W, ROLL_H}; }
    int  rollLo() const { return viewLo; }       // note de la ligne du bas
    int  rollHi() const { return viewHi; }       // note de la ligne du haut
    int  rowH() const { return ROLL_H / (viewHi - viewLo + 1); }
    int  rowY(int note) const { return ROLL_Y + ROLL_H - (note - viewLo + 1) * rowH(); } // haut de la ligne
    int  noteAt(int y) const;                    // note de la ligne sous le doigt, -1 : aucune
    const KeyMap& keyMap() const { return keys; }
    bool keyChosen(int note) const { return note >= 0 && note < 128 && ((keySel[note >> 5] >> (note & 31)) & 1); }
    static Rect midiModeRect(int k);  // PARAMETRES : tableau MIDI simple (0) / pro (1) / QCW (2)
    // Mode QCW : bobine 2 sur deux sorties (ontime + buck), tuile QCW a la place de MIDI.
    static bool qcwLayout;
    static constexpr int QCW_TOP = 216, QCW_BOTTOM = 300; // course des faders QCW (y)
    static Rect qcwGraphRect();       // forme du tir
    static Rect qcwFaderRect(int k);  // 0 WICK, 1 ONTIME, 2 AMPLITUDE, 3 DESCENTE, 4 TIRS/S
    static Rect qcwValueRect(int k);
    static Rect qcwShotRect();        // TIR : un tir
    static Rect qcwCoilRect();        // la bobine QCW (appui long : armer)
    const QcwParams& qcw() const { return qp; }
    uint32_t liveCoils() const { return liveMask; }
    uint32_t coilOntime(int c) const { return coilNote[c]; }
    int liveTarget() const { return liveSel; }
    static Rect newEnvRect();         // ENVELOPPES : NOUVELLE ENVELOPPE
    static Rect envCoilRect(int c);   // nouvelle / PERSO : bobines qui recoivent l'enveloppe
    static Rect envActionRect();      // nouvelle : ENREGISTRER ; PERSO : SUPPRIMER
    static Rect envCellRect(int i);   // ENVELOPPES : 0..5 systeme (gauche), 6..11 PERSO (droite)
    const EnvLib& envLib() const { return lib; }
    const Envelope& newEnv() const { return newDraft; }
    uint32_t newAssign() const { return assignMask; }
    const Envelope& coilEnvelope(int c) const { return coilEnv(c); }
    static Rect midiTrackRect();
    static Rect matrixRect(int row, int col, bool song = false); // -1 : entete ; song : page MORCEAU (ligne des pistes)
    static Rect trackCellRect(int col); // page MORCEAU : pistes d'un canal (-1 : etiquette)
    static Rect chanRect(int channel);
    static Rect allRect();
    static Rect noneRect();
    static Rect wifiRect();
    static Rect codeRect();
    static Rect modeRect();
    static Rect boxRect();
    static Rect playRect();
    static Rect endRect();
    static Rect playerLinkRect(); // page MIDI -> lecteur
    static Rect plLineRect(int n);
    static Rect scrollRect();
    static Rect plPrevRect();
    static Rect progRect();      // barre de progression du lecteur (toucher / glisser = aller a)
    static Rect plNextRect();
    static Rect letterBtnRect();
    static Rect letterRect(int i); // 0 : chiffres et signes, 1..26 : A..Z
    static Rect songDefRect();
    static Rect songSaveRect();
    static Rect songPlayRect();
    static Rect songTracksRect();
    static Rect trackRowRect(int n);
    static Rect trackValueRect(int n);   // canal d'une piste : toucher = choisir
    static Rect chanPickRect(int ch);    // page TRACKCH : canal 1..16 (0..15)
    static Rect keepPickRect();          // canal d'origine
    static Rect mutePickRect();          // piste muette
    static constexpr int TLINES = 6;
    const uint8_t* songTracks() const { return songT; }
    uint32_t chanTracks(int ch) const; // pistes (bits) qui jouent sur ce canal
    bool checked(int k) const { return plPos(k) >= 0; } // titre k dans la playlist
    int  plPos(int k) const;            // sa place dans la playlist (ordre d'ajout), -1 : absent
    int  titleOfKey(uint32_t key) const; // titre de la liste qui porte cette cle, -1 : absent
    int  nextChecked(int after) const;  // titre coche suivant dans la liste, -1 : aucun
    uint32_t playlistSize() const { return plN; }
    static Rect plCheckRect(int line);  // case a cocher d'une ligne du lecteur
    static Rect songPrevRect();         // lecteur : titre precedent (autour de lecture / pause)
    static Rect songNextRect();         // lecteur : titre suivant
    static Rect scanRect();             // lecteur sans fichier : CHERCHER
    int  prevChecked(int before) const;
    static Rect loopRect();             // lecteur : lire en boucle
    static Rect shuffleRect();          // lecteur : lecture aleatoire
    bool loopMode() const { return loopOn; }
    bool shuffleMode() const { return shuffleOn; }
    int  pickNext(int from, int dir);   // titre suivant / precedent selon playlist, boucle, aleatoire ; -1 : aucun
    void startSong(int k, int64_t nowUS);
    void drawModeIcon(const Rect& r, bool shuffle, uint16_t color);
    void skipSong(int dir, int64_t nowUS);
    void drawSkipIcon(const Rect& r, int dir);
    static Rect coilNameRect(int coil); // page BOBINES : nom (toucher = renommer)
    static Rect coilOutRect(int coil);  // page BOBINES : sortie cablee (toucher = choisir)
    static Rect coilRegRect(int coil);  // page BOBINES : registre (toucher = suivant)
    static Rect outPickRect(int k);     // page SORTIE : sortie k (0..5)
    int webSong() const { return wSel; }
    const uint8_t* webTracks() const { return wT; }
    const uint8_t* webMatrix() const { return wM; }
    static int initialOf(const char* name);
    int top() const { return listTop; }
    const uint8_t* songMatrix() const { return songM; }
    const MidiConfig& pushedMidi() const { return pushed; }
    static Rect midiLinkRect();   // lecteur -> page MIDI
    static constexpr int PLINES = 5;
    uint32_t lamps() const { return lampLit; }
    uint32_t channelLamps() const { return lit; }
    uint32_t gauge(int c) const { return gaugePct[c]; }
    uint32_t duty(int c) const { return dutyPerm[c]; }
    uint32_t notesShown(int c) const { return shownNotes[c]; }
    void drawStateTile(const Rect& r, int step);
    bool drawDoc(int i);
    void touchDoc();
    void drawStopTile(const Rect& r);
    void drawStateGauge(int which);
    uint32_t loadPct() const; // charge la plus forte des bobines (% de leur limite de duty)
    static void noteNames(uint32_t packed, char* s, size_t n);

    static Rect runRect();
    static Rect ackRect();
    static Rect coilRect(int coil);
    static Rect midiCardRect(int coil); // page MIDI : fiche de la bobine
    Rect coilBox(int c) const { return page == MIDI ? midiCardRect(c) : page == MENU ? homeCoilRect(c) : page == QCW ? (c == (int) Qcw::COIL ? qcwCoilRect() : Rect{0, 0, 0, 0}) : coilRect(c); }
    static Rect homeRect(int i);     // accueil : 6 tuiles (TRANSIENT, MIDI, LECTEUR, PARAMETRES, ETAT, libre)
    static Rect homeCoilRect(int c); // accueil : bobines en bas
    static Rect coilCountRect();     // BOBINES : 4 ou 6 bobines
    static int  coilsShown();        // bobines en service (4 ou 6)
    static Rect setupRect(int i);    // PARAMETRES : BOBINES, PROFILS, WI-FI, COULEURS
    static Rect themeRect(int i);    // COULEURS : une palette par ligne
    static int  themeCount();
    // Aide a l'ecran : 0 = cablage, 1 = manuel.
    int docKind() const { return docK; }
    int docSheet() const { return docS; }
    static int docCount(int kind);
    static int manualLines(int page);   // lignes d'une page du manuel (place : DOC_LINES)
    static constexpr int DOC_LINES = 12;
    int themeIndex() const { return theme; }
    static Rect backRect();
    static Rect trackRect(int row);
    static Rect minusRect(int row);
    static Rect plusRect(int row);

    // Bobines, liste de profils, fiche, clavier
    static Rect tableRect(int line);
    static Rect tableName(int line);
    static Rect listRect(int line);
    static Rect prevRect();
    static Rect nextRect();
    static Rect newRect();
    static Rect fieldRect(int field);
    static Rect dupRect();
    static Rect delRect();
    static Rect saveRect();
    static Rect keyRect(bool numeric, int row, int col);
    static Rect shiftRect();
    static Rect spaceRect();
    static Rect eraseRect();
    static Rect okRect();
    enum Layer { UPPER, LOWER, SYMBOLS };
    static const char* const* keyRows(bool numeric, int layer = UPPER);
    static constexpr size_t WIFI_MIN = 8, WIFI_MAX = 63;
    int keyLayer() const { return layer; }
    static constexpr int LINES = 6, FIELDS = 7, FIELD_CHANNELS = 6, KEYROWS = 4;

    const CoilProfile& draft() const { return edit; }
    int editedCoil() const { return editCoil; }
    const char* keyed() const { return keyText; }
    const char* hint() const { return midiHint(); }
    const char* message() const { return noticeUS ? noticeBuf : ""; }

    static constexpr int64_t HOLD_US = 800000;
    static constexpr int64_t DISARM_HOLD_US = 400000; // page Transient
    static constexpr int64_t REPEAT_DELAY_US = 400000;
    static constexpr int ROWS = 4;

private:
    enum { Z_BACK, Z_STOP, Z_HEAD, Z_RUN, Z_TITLE, Z_CURSOR, Z_STATUS, Z_COIL, Z_LAMP = Z_COIL + COIL_COUNT, Z_BODY = Z_LAMP + COIL_COUNT, Z_COUNT = Z_BODY + 13 };

    void touch(const Screen::Touch& t, int64_t nowUS);
    void hold(int64_t nowUS);
    void release();
    void shortTap();
    void draw(int64_t nowUS);
    bool drawZone(int zone, int64_t nowUS);
    uint32_t signature(int zone, int64_t nowUS);
    void drawCoil(int c);
    void drawTable(int line);
    void neon(const Rect& r, uint16_t color, uint16_t glow);
    void button(const Rect& r, const char* label, bool on, int font = BIG);
    void go(Page to);
    bool hasCoilRow() const { return page == MENU || page == TRANSIENT || page == MIDI || page == QCW; }
    bool hasRun() const { return (hasCoilRow() && page != MENU) || page == COILS; } // accueil : dans la tuile ETAT
    int  rows() const { return page == TRANSIENT ? ROWS : page == MIDI && !proLayout ? 1 : 0; }
    Engine::Mode runMode() const { return page == TRANSIENT ? Engine::TRANSIENT : page == MIDI ? Engine::MIDI : page == QCW ? Engine::QCW : Engine::mode(); }
    void pushTransient(int row);
    void clampTransient();
    uint32_t effectiveOntime(uint32_t coil) const;
    void repeat(int x, int y, int64_t nowUS);
    void touchMidi(int64_t nowUS);
    void touchMatrix(int64_t nowUS);
    void touchEnvs(int64_t nowUS);
    void touchEnvEdit();
    void faderTo(int y);
    void touchWifi(int64_t nowUS);
    void touchScan(int64_t nowUS);
    bool drawScan(int i);
    void touchPlayer(int64_t nowUS);
    bool drawPlayer(int i);
    bool startMidi(int64_t nowUS);
    void openPlayer();
    void scrollTo(int y);
    void openSong(int k);
    void touchSong(int64_t nowUS);
    void touchTracks();
    void touchTrackChannel();
    bool drawTrackChannel(int i);
    bool drawTracks(int i);
    uint32_t songUsed() const;
    int seekAt(int x) const;
    void drawOntime();
    void drawRunIcon(const Rect& r, bool running);
    void drawGauge(const Rect& r, uint32_t pct);
    bool drawCardTop(int c);
    void drawCardFoot(int c);
    // Page MIDI : pas de - / +, seulement le curseur.
    Rect rowMinus(int r) const { return page == MIDI ? Rect{0, 0, 0, 0} : minusRect(r); }
    Rect rowPlus(int r) const  { return page == MIDI ? Rect{0, 0, 0, 0} : plusRect(r); }
    Rect rowTrack(int r) const { return page == MIDI ? midiTrackRect() : trackRect(r); }
    void touchLetters(int64_t nowUS);
    bool drawLetters(int i);
    uint32_t letters();
    void syncMidi();
    const uint8_t* matrixShown() const { return page == SONG ? songM : mc.matrix; }
    char keyChar(int row, int col) const;
    bool drawWifi(int i);
    void drawLamp(int c);
    void remote(const WebCommand& c);
    void publish(int64_t nowUS);
    void touchChans();
    bool drawChans(int i);
    void midiChanged();
    bool drawMidi(int i);
    bool drawMatrix(int i);
    bool drawEnvs(int i);
    bool drawEnvEdit(int i);
    const char* keyName() const;
    static constexpr int KEY_ENV = 10, KEY_WIFI = 20, KEY_COIL = 30; // KEY_COIL : nom de la bobine nameCoil
    bool numeric() const { return keyField != 0 && keyField != KEY_WIFI && keyField != KEY_COIL; }
    int nameCoil = 0;
    int outCoil = 0;                    // page SORTIE : bobine dont on choisit la sortie
    // QCW : reglages du tir (memoire vive, comme le Transient), fader tenu.
    QcwParams qp;
    int      qcwK = -1;
    void     touchQcw(int64_t nowUS);
    void     qcwFaderTo(int y);
    float    qcwPos(int k) const;
    void     qcwText(int k, char* s, size_t n) const;
    bool     drawQcw(int i);
    void     setDashboard(uint32_t mode, int64_t nowUS);
    uint32_t dashboard() const { return qcwLayout ? Settings::DASH_QCW : proLayout ? Settings::DASH_PRO : Settings::DASH_SIMPLE; }
    bool drawOutPick(int i);
    void touchOutPick(int64_t nowUS);
    const char* midiHint() const;
    void say(const char* text, int64_t nowUS);
    bool confirm(int id, const char* text, int64_t nowUS);
    void back(int64_t nowUS);
    void touchCoils(int64_t nowUS);
    void touchList(int64_t nowUS);
    void touchEdit(int64_t nowUS);
    void touchKeys(int64_t nowUS);
    void openKeys(int field);
    void acceptKey(int64_t nowUS);
    void fieldText(int field, char* s, size_t n) const;
    void fieldRange(int field, uint32_t& lo, uint32_t& hi) const;
    bool drawList(int i);
    bool drawEdit(int i);
    bool drawKeys(int i);
    void drawRow(int row);
    uint32_t rowValue(int row) const;
    void setRow(int row, float pos);
    void stepRow(int row, int dir, uint32_t size = 1);
    float rowPos(int row) const;
    void rowRange(int row, uint32_t& lo, uint32_t& hi) const;
    uint32_t maxOntime() const;
    void invalidate();

    Page page = MENU;
    TransientParams p;              // derniers reglages communs
    TransientParams q[COIL_COUNT];  // ceux de chaque bobine
    int target = -1;                // -1 : toutes
    uint32_t note = 0;              // ontime de note MIDI
    MidiConfig mc;
    bool mcDirty = false;            // reglages MIDI a enregistrer (automatiquement)
    // Playlist : titres coches (cles), enregistree seule comme les reglages MIDI.
    uint32_t plKeys[Settings::MAX_PLAYLIST] = {};
    uint32_t plN = 0;
    bool     plDirty = false;
    int      theme = 0;                  // palette affichee
    int      docK = 0, docS = 0;         // aide : sorte, page
    bool     themeDirty = false;
    int64_t  themeChangedUS = 0;
    bool     loopOn = false, shuffleOn = false;
    uint32_t played[8] = {};             // aleatoire : titres deja joues (bits)
    uint32_t rng = 0x9e3779b9u;
    int64_t  plChangedUS = 0;
    Player::State plSeen = Player::IDLE; // pour reperer la fin d'un titre
    int      plSeenCur = -1;
    int64_t mcChangedUS = 0, nowSeen = 0;
    static constexpr int64_t MIDI_SAVE_US = 1500000; // apres le dernier changement
    int envIndex = 0;
    Page keyReturn = EDIT;
    uint32_t sig[Z_COUNT] = {};
    bool     valid[Z_COUNT] = {};
    int      part[Z_COUNT] = {};
    int      cursor = 0;

    // Doigt
    bool    pressed = false;
    int     px = 0, py = 0;
    int64_t pressUS = 0;
    int     holdCoil = -1, dragRow = -1;
    int     stepR = -1, stepDir = 0, steps = 0;
    int64_t stepUS = 0;
    int     holdPct = 0;
    int     titleEnd = 300;
    bool    blink = false;

    uint32_t lastFired[COIL_COUNT] = {}, lampLit = 0;
    int64_t  lampUS[COIL_COUNT] = {};
    uint32_t shownNotes[COIL_COUNT] = {};
    uint32_t shownHz[COIL_COUNT] = {};   // page MIDI : frequence jouee par chaque bobine
    int64_t  notesUS[COIL_COUNT] = {}, publishUS = 0;
    uint32_t lastNotes[16] = {}, lit = 0;
    int64_t  litUS[16] = {};
    uint32_t showBytes[2] = {}, showVoices = 0, notesSeen = 0;
    int64_t dutyUS = 0;
    uint32_t lastSum[COIL_COUNT] = {};
    uint32_t dutyPerm[COIL_COUNT] = {};
    uint32_t lastFiredN[COIL_COUNT] = {};
    uint32_t gaugePct[COIL_COUNT] = {}; // duty reel, en % de la limite de duty de la bobine
    char     noticeBuf[72] = {};
    uint32_t noticeSeq = 0;
    int64_t  noticeUS = 0;
    bool     noticeDisarm = false;       // le message demande de desarmer : le toucher desarme tout
    // Enveloppes PERSO (enregistrees seules, bobines desarmees) et nouvelle enveloppe en cours :
    // les bobines cochees la jouent en direct jusqu'a ENREGISTRER (ou la sortie de la page).
    EnvLib   lib = {};
    Envelope newDraft = {};
    uint32_t assignMask = 0;
    bool     libDirty = false;
    int64_t  libChangedUS = 0;
    bool     coilPage() const { return page == ENVNEW || (page == KEYS && keyReturn == ENVNEW); }
    const Envelope& serviceEnv() const { return mc.env[mc.envMode ? mc.envMode - 1 : 0]; }
    // Enveloppe actuelle d'une bobine : modifiee, sinon sa PERSO, sinon l'enveloppe systeme en service.
    const Envelope& coilEnv(int c) const
    {
        if (coilPage() && ((assignMask >> c) & 1)) return newDraft;
        if (!presetMode && ((liveMask >> c) & 1)) return liveEnv[c];
        if (lib.use[c]) return lib.user[lib.use[c] - 1];
        return serviceEnv();
    }
    const Envelope& curEnv() const
    {
        if (coilPage()) return newDraft;
        return envIndex < (int) MidiConfig::ENVELOPES ? mc.env[envIndex] : lib.user[(envIndex - MidiConfig::ENVELOPES) % EnvLib::USER];
    }
    bool     envEditable() const { return coilPage(); }
    Envelope& workEnv() { return newDraft; } // enveloppe en cours de creation
    void     syncCoilEnvs();              // enveloppes des bobines vers le moteur (effet immediat)
    void     libChanged();                // enregistrement differe
    void     saveNewEnv(int64_t nowUS);
    void     deleteUserEnv(int k);
    int      coilsUsing(int n, char* out, size_t size) const;
    int      knobK = -1;                 // fader d'enveloppe tenu
    int      proK = -1;                  // fader du tableau pro tenu
    // Tableau pro : enveloppe live de chaque bobine (memoire vive) ; cible des faders.
    Envelope liveEnv[COIL_COUNT] = {};
    uint32_t liveMask = 0;
    int      liveSel = -1;               // -1 : toutes les bobines ; sinon la bobine reglee (individuel)
    int      lastIndiv = 0;              // derniere bobine choisie en individuel
    uint32_t coilNote[COIL_COUNT] = {};  // ontime MIDI (%) de chaque bobine (individuel)
    uint32_t shownNote() const { return liveSel >= 0 && proLayout ? coilNote[liveSel] : note; }
    void     setAllNotes(uint32_t pct);   // toutes les bobines
    uint32_t maxNote() const;
    bool     presetMode = false;         // PRESET : enveloppes enregistrees (les reglages live sont effaces)
    // Fiches de bobine : appui court = choisir, appui long = armer / desarmer (Transient ; pro,
    // notes choisies sur le clavier : la fiche touchee les recoit).
    bool     coilSelect() const { return page == TRANSIENT || (page == MIDI && proLayout && anyChosen()); }
    const Envelope& proShown() const { return coilEnv(liveSel < 0 ? 0 : liveSel); }
    bool     proLive() const { return !presetMode && (liveSel < 0 ? liveMask != 0 : (liveMask >> liveSel) & 1); }
    bool     proDirty = false;
    int64_t  proChangedUS = 0;
    void     proFaderTo(int y);
    bool     drawMidiPro(int i);
    bool     drawFader(int z, const Rect& r, int top, int bottom, const char* name, float p, const char* value, const Rect& v, bool live, bool held);
    int      confirmId = 0;
    int64_t  confirmUS = 0;
    // Tableau pro : clavier (notes -> bobine), enregistre seul comme les reglages MIDI.
    KeyMap   keys = {};
    uint32_t keySel[4] = {};             // notes choisies (bits)
    uint32_t selBefore[4] = {};          // choix au debut du glisser
    int      keyDrag = -1;               // doigt sur la grille : 1 choisit, 0 enleve ; -1 : ailleurs
    int      keyFrom = -1, keyLast = -1; // note touchee au depart, derniere sous le doigt
    int      viewLo = 36, viewHi = 83;   // notes affichees
    int      heardLo = 127, heardHi = 0; // notes entendues depuis l'arrivee sur la page
    int64_t  drawUS = 0;                 // date du dessin en cours (defile)
    int      sweepCol = -1;              // derniere colonne dessinee du defile
    void     rollView();                  // etendue affichee : morceau, notes entendues, C2..B5
    void     dragKeys(int note);          // glisser : de la note de depart a celle-ci
    bool     drawRollSide(int part);      // noms des do et colonne des notes
    void     drawSweep();                 // colonnes du defile depuis la derniere dessinee
    bool     keysDirty = false;
    int64_t  keysChangedUS = 0;
    bool     anyChosen() const { return keySel[0] | keySel[1] | keySel[2] | keySel[3]; }
    void     choose(int note, bool on) { if (note >= 0 && note < 128) { if (on) keySel[note >> 5] |= 1u << (note & 31); else keySel[note >> 5] &= ~(1u << (note & 31)); } }
    void     pushKeys();                  // vers le moteur : le clavier en mode pro, rien sinon
    void     assignKeys(int coil, int64_t nowUS); // notes choisies -> bobine (deja a elle : AUTO)

    int         pickCoil = -1;   // -1 : gestion de la liste
    int         listTop = 0;
    int         editIndex = -1;  // -1 : nouveau
    int         editCoil = -1;   // limites d'une bobine, depuis la page Bobines
    CoilProfile edit = {};
    bool        dirty = false;
    int         keyField = 0;
    char        keyText[WIFI_MAX + 1] = {};
    bool        keyFresh = false;
    int         layer = UPPER;
    char        boxName[33] = {};
    int         pickFile = 0;
    int         holdFile = -1;       // appui sur un titre : court = lire, long = reglages
    bool        dragList = false;    // curseur de defilement de la liste
    int         seekS = -1;          // barre du lecteur tenue : date visee (s)
    uint32_t    lastTrips = 0;
    int         songIndex = -1;
    uint32_t    songKeyV = 0;
    uint8_t     songM[16] = {};
    uint8_t     songT[16] = {};      // piste -> canal (SongMap)
    uint8_t     pushedT[16] = {};    // aiguillage envoye au lecteur
    int         trackTop = 0;
    int         pickTrack = 0;           // piste dont on choisit le canal
    // Reglages d'un morceau depuis la page web (independants de ceux de l'ecran)
    int         wSel = -1;
    uint8_t     wM[16] = {}, wT[16] = {};
    bool        wDirty = false, wOwn = false;
    char        wMsg[48] = {};
    int64_t     wMsgUS = 0;
    bool        songDirty = false;
    uint32_t    letterMask = 0, letterCount = 0xffffffff;
    MidiConfig  pushed = {};
};
