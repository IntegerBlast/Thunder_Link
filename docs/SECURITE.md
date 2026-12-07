# Sécurité

> **Une bobine Tesla peut tuer**, par la haute tension de sortie comme par le circuit primaire alimenté par
> le secteur. Ce logiciel est fourni **sans aucune garantie** (licence MPL-2.0, sections 6 et 7). Les protections
> ci-dessous limitent ce que l'interrupteur demande à la bobine ; elles ne rendent pas une bobine sûre.

## Ce que le programme garantit

**Armement**

- À l'allumage, toutes les bobines sont **désarmées** et l'ontime vaut **0**.
- On arme une bobine **uniquement sur l'écran**, par un appui long (0,8 s). La page web ne peut ni armer,
  ni acquitter, ni lancer.
- Une bobine désarmée ne reçoit **aucune** impulsion, quelle que soit la source (Transient, MIDI, lecteur).
- Changer le profil, la sortie physique ou le nombre de bobines en service exige des bobines désarmées.

**Plafonds** (`src/Config.h`, modifiables seulement à la compilation)

| Plafond | Valeur |
|---|---|
| Ontime maximal | 1000 µs |
| Offtime minimal | 10 µs |
| Duty maximal | 20 % |
| Ontime minimal (plus court : supprimé) | 2 µs |

Chaque bobine a en plus les limites de son **profil** (ontime min et max, offtime min, duty max, voix), toujours
ramenées sous ces plafonds. Le duty est contrôlé sur une **fenêtre glissante** : sur n'importe quelle durée de
100 ms, l'ontime total ne dépasse pas le duty maximal. Au-delà, l'ontime est réduit (duty affiché en jaune).

**Mode QCW**

En mode QCW (PARAMÈTRES > MODE > QCW), la bobine QCW a ses propres plafonds, à la place de ceux ci-dessus et des
profils (`src/Config.h`, vérifiés au départ de chaque tir) :

| Plafond QCW | Valeur |
|---|---|
| Ontime d'un tir | 23,6 ms |
| Montée de la rampe | 18 ms |
| Crête du buck (WICK + AMPLITUDE) | 253 / 255 |
| WICK | 50 / 255 |
| Écart entre deux tirs | 40 ms au moins (25 tirs par seconde) |

- **Les profils ne s'appliquent pas à la QCW** : un tir dure des millisecondes, bien au-delà du plafond de
  1000 µs des autres bobines. Choisir WICK, AMPLITUDE et ONTIME d'après son buck et son pont, en commençant bas
  (AMPLITUDE vaut 0 à l'allumage).
- Il faut armer la QCW sur l'écran ; la sortie du buck (bobine 3) ne s'arme jamais. Changer de mode exige des
  bobines désarmées.
- Désarmer ou toute cause d'arrêt coupe **les deux sorties aussitôt**, même en plein tir.
- Le PWM du buck part par morceaux d'environ 2 ms, remis seulement tant que la QCW est armée : si le programme
  s'arrête, le buck retombe à 0 au plus tard à la fin du morceau. Un tir qui ne se termine pas est arrêté par un
  filet de sécurité (broches à 0) 20 ms après sa fin la plus tardive possible (`src/engine/Qcw.h`).

La sortie elle-même (`src/engine/Output.cpp`) refait les contrôles en dernier : tout ontime au-dessus du
plafond est ramené au plafond, et l'offtime minimal est toujours respecté.

**Arrêts**

Chaque cause coupe les sorties, désarme **toutes** les bobines et reste mémorisée (`src/safety/Safety.h`) :

| Cause | Déclenchement |
|---|---|
| E-STOP OUVERT | Contact de l'arrêt d'urgence ouvert ou fil coupé (filtré sur 3 ms) |
| ÉCRAN PERDU | L'écran ne répond plus depuis 0,75 s |
| ARRÊT ÉCRAN | Tuile ARRÊT D'URGENCE |
| ARRÊT WEB | STOP de la page web |
| MOTEUR BLOQUÉ | Le moteur d'impulsions ne s'est pas signalé depuis 100 ms |

Ensuite rien ne repart seul : la cause doit avoir disparu, puis il faut **acquitter sur l'écran**, **réarmer**
chaque bobine et **relancer**.

Les notes MIDI sont aussi coupées si un flux qui émettait de l'Active Sensing se tait (câble débranché).

**Matériel de sortie**

Les impulsions sont produites par le périphérique RMT de l'ESP32, qui termine **toujours** une impulsion au
niveau de repos, même si le programme plante ou pendant une écriture en flash (`src/hal/RMTOut.h`). La
résistance de 10 kΩ entre base et masse de chaque transistor garde les émetteurs éteints au démarrage et
pendant un flash.

## Ce que le programme ne fait pas

- **Il ne coupe pas l'énergie.** Le bouton coup de poing doit avoir un **second contact** qui coupe le +5 V des
  émetteurs optiques ; prévoir aussi la coupure de l'alimentation de la bobine.
- **Le STOP de la page web est un confort, pas une sécurité** : près d'une bobine, le Wi-Fi peut décrocher.
- **Blinder le boîtier.** Il a fonctionné sans aucun problème à 1,30 m des éclairs d'une bobine en marche, avec un
  bon blindage ; sans blindage, ce n'est pas garanti.
- **Il ne connaît pas votre bobine.** Les limites des profils sont à choisir d'après votre pont, vos IGBT et
  votre primaire ; le profil « Prudent » de départ n'est pas une garantie.

## L'arrêt d'urgence physique

- Contact NF entre 3,3 V et GPIO34 (1 kΩ en série, 10 kΩ et 100 nF vers la masse) : fermé = marche,
  ouvert ou fil coupé = arrêt.
- **Activé dans ces sources** (`#define ESTOP_FITTED 1`). `ESTOP_FITTED 0` l'ignore, pour des essais sur table
  sans aucune bobine ; l'écran affiche alors « E-STOP DÉSACTIVÉ » en permanence.
- Câblage, contrôle au multimètre et essais : [`Guide_arret_urgence.pdf`](Guide_arret_urgence.pdf).
  À refaire après chaque modification du câblage.

## Avant de brancher une bobine

1. Arrêt d'urgence câblé, `ESTOP_FITTED 1`, essais du guide réussis (bouton enfoncé, fil débranché, second contact).
2. Profils réglés pour chaque bobine, chaque bobine reliée à la bonne sortie (PARAMÈTRES > BOBINES).
3. Sorties contrôlées à l'oscilloscope, bobines débranchées : bonne largeur, bonne voie, rien au démarrage ni
   pendant un flash.
4. Premier essai à ontime faible, en Transient, bouton à portée de main.
