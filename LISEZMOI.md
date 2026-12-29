# Thumpsten

Générateur de kicks (hardstyle en particulier), instrument VST3/CLAP prévu pour Windows et Linux
(LV2 sous Linux), même structure que Brimstone, Tinplate et Noise Padifier. Nom : *thump* +
*tungsten*. Étude et décisions : `../ETUDE_KICK_HARDSTYLE.md`. **Licence : GPL 3 ou ultérieure**
(`COPYING`).

**État : étape 1 faite** (moteur, tests, outils ; 2026-12-01) ; **étape 2a faite** (2026-12-02 :
legato, Glide de la tenue, automation dans la queue) ; **étape 2b-1 faite** (2026-12-02 : greffon
DPF VST3/CLAP Windows et Linux, LV2 Linux, MIDI, cache des kicks ; validateur VST3 47/47 Linux et
Windows) ; **étape 2b-2 faite** (2026-12-02 : interface NanoVG, captures `doc/captures/`) ;
programme autonome et clavier à l'écran repliable (2026-12-02, § « Programme autonome » et
« Interface ») ; **PUNCH** (2026-12-02, § « Moteur », « Interface ») ; **étape 3 faite**
(2026-12-02) : version 1.0.0, installateur, manuels FR/EN, `README.md`, notice des tiers
(§ « Étape 3 ») ; **release GitHub `v1.0.0` publiée** (2026-12-02, dépôt passé public ; demande de
l'utilisateur avant l'écoute et le vrai hôte), puis **`v1.1.0`** (2026-12-04) et **`v1.2.0`** (2026-12-08) et **`v1.3.0`** (2026-12-09) et **`v1.4.0`** et **`v1.5.0`** (2026-12-29, § « Pour reprendre »). Restent les préréglages à l'oreille et l'essai dans
un vrai hôte. **Tout changement livré demande un nouveau numéro** (`getVersion`, installateur,
manuels, README).

## Fichiers
- `README.md` (anglais, pour GitHub), `COPYING` (GPL 3), `THIRD_PARTY_LICENSES.txt` (DPF, NanoVG,
  pugl, CLAP, DejaVu Sans, stb, RtAudio et RtMidi du programme autonome, en-têtes LV2).
- `installer/thumpsten.nsi` : installateur Windows (NSIS, lancé par `build.sh` si `makensis` est
  là) → `bin/Thumpsten-<version>-setup.exe`.
- `doc/manuel.tex`, `doc/manual.tex` (manuels FR et EN, 12 pages, PDF suivis), `doc/figures.py`
  (figures `doc/fig_*.pdf`, `fig_*_en.pdf`, calculées par `build/render`).
- `plugin/ThumpstenParams.hpp` : paramètres (symbole, nom, unité, bornes, défaut), formes de
  distorsion, préréglages d'usine (défauts + réglages donnés).
- `plugin/KickEngine.hpp` : le moteur (en-tête seul) : `KickVoice` (une voix, `start`, `release`,
  `process`, `setBend`, `setNote`, `setLiveParams`), `renderKick` (le kick entier dans un tampon),
  `renderKickAndTail` (de plus, la voix copiée au début de la queue). Chaîne et lois détaillées dans
  l'en-tête.
- `plugin/PunchSample.hpp` : le punch tiré d'un fichier WAV (lecture, texte de l'état `punch`, table
  suréchantillonnée lue par le moteur ; en-tête du fichier).
- `plugin/UserEnvelope.hpp` : les courbes dessinées par l'utilisateur (volume de la sortie,
  six courbes libres ; points, tension, texte, `EnvelopeRunner` pour le moteur ; en-tête du fichier).
- `tests/test_engine.cpp` : 1164 vérifications (liste en tête du fichier) ; `tests/bench_cpu.cpp` :
  coût par préréglage.
- `plugin/KickPlayer.hpp` : le lecteur, hors DPF : notes MIDI → kicks (modes, legato, fondu de
  3 ms), cache des kicks par note rendu par un fil, échanges sans verrou (en-tête du fichier).
- `plugin/ThumpstenPlugin.cpp`, `DistrhoPluginInfo.h`, `Makefile` : le greffon DPF (instrument,
  `Instrument|Drum`, sortie stéréo = le même kick sur les deux canaux, sauf kick stéréo, latence déclarée, 99
  paramètres : ceux de `ThumpstenParams.hpp` dans le même ordre + niveau de sortie et réglages de PLAY).
- `plugin/ThumpstenUI.cpp` : l'interface (en-tête du fichier ; § « Interface » ci-dessous) ;
  `ThumpstenPrefs.hpp` (thème, `thumpsten.conf`), `ThumpstenUserPresets.hpp` (préréglages de
  l'utilisateur, dossier `presets/` à côté), repris de Noise Padifier ; `tests/test_prefs.cpp`,
  `tests/test_user_presets.cpp`.
- `tests/test_player.cpp` : 237 vérifications du lecteur (liste en tête ; aucune allocation dans
  `process()`, `operator new` compté).
- `tools/clap_host.cpp` → `build/clap_host` : hôte CLAP minimal (notes, réglages datés, WAV) ;
  `tools/check_plugin.py` : le greffon Linux joue le kick de `render` (à 1e-6), lancé par
  `build.sh` ; `tools/validate_vst3.sh` : validateur VST3 de Steinberg (SDK déjà dans
  `../noise_padifier_vst3/build/vst3val`).
- `tools/render.cpp` → `build/render` : kick en WAV (flottant 32 bits, stéréo si le kick l'est).
  `render -l` liste paramètres et préréglages ; `render -p Raw -n 31 drive1=30 kick.wav` ;
  mode Live tel que le joue le greffon : `-s 900` (Sustain, touche tenue 900 ms), `-b 12@500`
  (Bend de +12 demi-tons à partir de 500 ms), `-g 36@700` (legato vers la note 36 à 700 ms),
  `-a high_cut2=800@400` (automation à 400 ms) ; `-b`, `-g`, `-a` répétables.
- `tools/analyse_kick.py` (K-D6) : hauteur dans le temps (passages par zéro et YIN), niveau RMS,
  spectre de la queue, harmoniques, spectrogrammes ; plusieurs fichiers superposés
  (`analyse_kick.py ref.wav rendu.wav -o fig.png --tail 100 300`). Lit les WAV PCM 16/24/32 bits et
  flottants.
- `build.sh` : tests (options strictes, puis celles de DPF : `-O3 -ffast-math`, C++11), outils,
  greffon et programme autonome Windows (`bin/windows/`) et Linux (`bin/linux/`), essai de bout
  en bout ;
  `./build.sh tests` : tests et outils seuls ; `BENCH=1 ./build.sh` ajoute le coût des
  préréglages. DPF : même version et même correctif (`patches/`) que les autres greffons, clone
  dans `dpf/` (ignoré).

## Moteur
Une voix calculée échantillon par échantillon à F fois la fréquence de l'hôte (F = 8 à 44,1 et
48 kHz, 4 à 88,2 et 96 kHz, 2 à 176,4 et 192 kHz ; ≥ 352,8 kHz), ramenée à la fréquence de l'hôte
par des demi-bandes FIR causaux (Kaiser β = 10, 31, 63 et 191 coefficients) : **latence 57
échantillons à 44,1 et 48 kHz** (1,2 ms), 55 à 96 kHz, 47 à 192 kHz.

Chaîne : sinus (ou Wave : triangle, dent de scie, carré, mélange de deux voisines ; ajout du 2026-12-08) dont la hauteur tombe de Pitch start à la note (+ Tune), courbe réglable entre une
chute exponentielle en Hz et en octaves (Pitch curve) ; amplitude
Attack (cosinus), Hold, Decay (exponentielle, -60 dB) ; **trois étages de distorsion** (Off, Soft
tanh, Hard, Fold sinusoïdal, Asym tanh biaisé ; Drive ; puis coupe-bas, cloche, coupe-haut et trois autres cloches) ; entre
les étages 1 et 2, une **cloche résonante balayée** (Sweep) ; **punch** (décision du 2026-12-02) :
second oscillateur, sinus ou triangle, indépendant de la note (ni Tune, ni legato, glide, bend),
hauteur Punch end × (Punch start / Punch end)^exp(−t / Punch time), niveau Punch level au départ puis
-60 dB à Punch decay, passe-bas Punch tone (12 dB/octave, coupé au maximum), arrêté à -120 dB, en
temps réel (le Sustain ne le tient pas) ; ajouté **avant l'étage 1** (Pre : distordu avec le corps,
niveau relatif au sinus du corps) ou **après l'étage 3** (Post : propre, avec le clic, en dBFS) ;
Punch level au minimum (défaut, tous les préréglages) : coupé, kicks identiques au bit à ceux d'avant
(288 rendus comparés, 6 préréglages, 44,1 à 192 kHz, modes Rendered et Live, deux jeux d'options).
Triangle naïf : son repliement reste < -60 dB dans la bande gardée pour un départ à 10 kHz ;
+ **clic** (bruit sous enveloppe,
passe-bande à Click tone, limité à 18 kHz, crête = Click level) ; coupe-bas de sortie, Output,
écrêteur doux (linéaire jusqu'à -3 dBFS, épaule tanh jusqu'à 0 dBFS), fondu de fin (Fade), plafond
dur à 0 dBFS après la décimation (dépassement des filtres seulement).

**Deux modes** (paramètre Mode, décision de l'utilisateur : « les deux, au choix ») :
- *Rendered* : le kick entier est calculé d'avance (`renderKick`), le greffon le rejoue (note-off
  ignoré, CPU quasi nul pendant le jeu) ;
- *Live* (précision de l'utilisateur : seule la queue a besoin du direct, pour la tenir et la
  « pitchbender » en automation) : **tête pré-rendue, queue en direct**. `renderKickAndTail` calcule le
  kick et copie la voix au **début de la queue** (`tailStartSamples` : premier multiple de 0,5 ms où
  la hauteur est à moins d'un demi-ton de la note, glide compris, au plus tard à la fin
  d'Attack + Hold ; 107 ms pour Euphoric) ; le greffon rejoue la tête depuis le tampon puis fait
  tourner la copie (≈ 5 % d'un cœur pendant la queue seulement). Dans la queue :
  - **Sustain** : passé Attack + Hold, la queue reste à plein niveau tant que la touche est tenue (le
    temps de l'enveloppe s'arrête : Decay et le reste de Length partent au relâchement ; chute
    de hauteur, balayage et clic suivent le temps réel). Note relâchée avant la fin de Hold : le kick
    ordinaire. **Hold borné** (décision du 2026-12-02, tous modes) : Attack + Hold finit au plus tard
    au début du fondu de Length (`holdSamples`), si bien que Sustain tient aussi un kick court ; au
    relâchement ne reste que le fondu (étiré par Release / Decay). Kicks changés : ceux dont
    Length < Attack + Hold + Fade (la chute part au début du fondu ; Default à Length 100 ms : écart
    -29 dB du pic dans les 5 derniers ms ; Fade 50 ms : -14 dB) ; préréglages identiques au bit.
    **Length réelle au moins Attack + Fade** (décision du 2026-12-02, `lengthSamples`) : la montée
    va au bout et Sustain tient toujours à plein niveau ; kicks changés : Length < Attack + Fade
    (Attack 100, Length 50, Fade 10 : 50 → 110 ms). Avant le 2026-12-02, une
    Length plus courte que le début de la queue écrivait hors du tampon et faisait planter l'hôte,
    en Rendered aussi (le cache se prépare en Live) ; le début de la queue est borné au tampon.
  - **Release** (ms, 10-3000, **Sustain seulement**, demande de l'utilisateur du 2026-12-02) : au
    relâchement d'une queue tenue, la chute jusqu'à -60 dB prend Release au lieu de Decay, et le
    reste de Length et Fade sont étirés par Release / Decay (`endSustain`, une fois ; la position
    dans le fondu est gardée). Au minimum (défaut) : comme Decay, kicks d'avant **identiques au
    bit** ; Release = Decay aussi. Raison : avec une forte distorsion, le timbre change quand le
    niveau baisse (préréglage `test1` de l'utilisateur : Drive 1 8,4 dB, cloche de 222 Hz à +24 dB,
    Drive 2 21,9 dB ; la période vacille de 24,25 à 22,2 ms dans les 50 ms qui suivent le
    relâchement, comme à la fin du Hold d'un kick ordinaire, où l'attaque le masque) ; après une
    longue tenue, cela s'entend. Mesuré sur `test1` : Release 2000 ms, creux à 23,4 ms ; 3000 ms,
    23,65 ms, étalés sur 300 ms. Arrondir le début de la chute (essayé hors dépôt) n'aidait presque
    pas. Paramètre `release` placé après `glide_time`, bouton dans PLAY (demande de l'utilisateur ;
    indices des suivants décalés : dépôt non publié). Decay et Length portés de 2 à 3 s, Release limité à 3 s, le même jour
    (demande de l'utilisateur ; 5 s essayé puis jugé trop long). Coût du kick affiché par
    l'interface, recalculé au plus toutes les 60 ms pendant qu'un réglage bouge (options du greffon,
    un cœur, préréglages d'usine) : proportionnel à Length, 14 ms à 450 ms, 58 ms à 2 s (machine au
    repos), environ 6 fois celui de 450 ms à 3 s. Cache du greffon : jusqu'à 16 kicks de 3 s,
    environ 9 Mo à 48 kHz, 37 Mo à 192 kHz.
  - **Enveloppes dessinées** (`KickEnvelopes` ; depuis le 2026-12-29 le dry/wet passe par les courbes libres, § « Pour
    reprendre ») : **volume de la sortie** (demande de l'utilisateur
    du 2026-12-02 ; ses choix : avant le Clipper, temps en fraction de Length, gain 0 à 100 %, figée
    pendant le Sustain) et **dry/wet de chaque étage** (demande du même jour, à la place d'enveloppes
    de gain entre les étages : niveau prévisible ; x + w (étage(x) - x) autour de l'étage entier,
    forme et filtres ; w = 0 : étage non entendu, identique au bit à l'étage OFF ; pas de dry/wet
    pour SWEEP, qu'un gain de cloche fait déjà ; avec des filtres d'étage actifs, un wet partiel
    adoucit leur effet, petit creux possible près de la coupure). Chacune : points (u, g) de 0 à 1 (u en fraction de la longueur réelle, `lengthSamples`),
    32 au plus, les bouts à u = 0 et 1 ; tension par segment, -1 à 1 :
    g0 + (g1 - g0) (e^{a v} - 1) / (e^a - 1), a = 10 t signe(g0 - g1) (t > 0 : le segment se
    bombe vers le haut quel que soit son sens). Le volume multiplie le signal après Output, avant
    l'écrêteur doux ; toutes au temps te / Length (te figé par le Sustain ; au relâchement d'une
    queue tenue avec Release, leur reste est étiré comme le reste de Length). Plates (défaut) :
    sautées, **kicks identiques au bit**. e^{a v} suivi par un produit par échantillon (une
    exponentielle par segment ; une par échantillon coûtait +15 à +18 % pour la seule sortie).
    Coût mesuré (options du greffon, un cœur, médiane de 15, Euphoric et Raw) : la sortie seule à
    4 segments tendus, -2 à +3 % (bruit) ; les quatre enveloppes tendues à la fois, +9 à +15 %.
    Texte d'une enveloppe « u:g:t u:g:t … » (9 chiffres : relu au bit) ; du jeu
    « out=…|stage1=…|stage2=…|stage3=… », plates omises. Transmis au greffon par l'état DPF
    `envelopes` (pas réservé à l'interface ; vide : plates), confié au fil audio par un `try_lock`
    dans `run` ; dans le lecteur, réglage du son comme un paramètre (nouvelle génération du cache) ;
    un kick qui sonne garde les siennes. Font partie des préréglages de l'utilisateur (ligne
    `envelopes=`, absente : plates) et des jeux A/B ; préréglages d'usine (menu ou programme de
    l'hôte) : plates ; RANDOM les garde. `render -e` (une enveloppe seule : le volume).
  - **Glide** (demi-tons, **Sustain seulement**, décision du 2026-12-02) : la queue glisse de Glide
    demi-tons, linéairement, en **Glide time** (ms) **depuis le début de la queue**
    (`tailStartSamples`), tant que la touche est tenue ; elle s'arrête au relâchement et garde sa
    hauteur pendant le Decay. Sans sustain (mode Rendered compris), Glide est sans effet.
  - **Legato** (0/1) et **Portamento** (ms) : une note jouée pendant qu'une autre est tenue ne
    relance pas de kick ; `setNote` fait glisser la queue vers elle, linéairement en demi-tons, en
    Portamento (0 : saut). Pile de notes dans le greffon : relâcher la dernière revient à la
    précédente encore tenue.
  - **Bend** (paramètre, demi-tons ±24, `setBend`) : multiplie la fréquence par 2^(bend/12), lissé
    (constante de temps 5 ms, mis à jour tous les 8 échantillons internes) ; la tête pré-rendue n'est
    pas courbée (décision du 2026-12-02 : gardé ainsi ; un Bend non nul courbe la queue de chaque
    kick, à remettre à 0 par l'utilisateur). Molette MIDI : ±12 demi-tons ajoutés à
    Bend (`KickPlayer::setWheel`, 2026-12-29, à la demande de l'utilisateur ; ignorée auparavant), Live seulement ; CC 121 la remet à 0.
  - **Automation dans la queue** (`setLiveParams`) : Drive, Low cut, Peak freq/gain/Q, High cut des
    trois étages, Out low cut, Output ; valeurs lissées (5 ms ; fréquences en octaves, gains en dB),
    coefficients refaits tous les 8 échantillons internes pendant le mouvement (tous les 32, un bruit
    de pas à 12 kHz s'entendait : test 15). Un filtre éteint au départ est contourné jusqu'à ce qu'on
    le bouge ; allumé, il part comme s'il avait laissé passer son entrée, et reste allumé à l'extrémité
    de sa plage quand on le remet à « off » (le contourner ferait sauter la phase). Formes, balayage,
    clic, enveloppes : pris au note-on.

Sans sustain, legato, bend ni automation, les deux modes donnent **les mêmes échantillons au bit
près** (test 3), et
tête + queue en direct ceux d'une voix en direct depuis le début (test 11), y compris avec
`-ffast-math` : `start()` et `process()` ne sont jamais intégrés ni clonés (`THUMPSTEN_NOINLINE` :
`noinline, noclone` sous GCC), sinon le compilateur arrondit différemment chaque copie (2026-12-02 :
un clone `.constprop` de `process()` pour une longueur de bloc constante faisait échouer le test 6
du lecteur) ; la voix (sans pointeur) se copie telle quelle.

Déterministe (graine fixe du clic) ; `start()` et `process()` n'allouent pas (`start()` refait la
crête du clic quand ses réglages changent, ≤ 1 ms) ; dénormaux mis à zéro pendant `process()`
(état du FPU de l'appelant rendu, test 10). Hauteur calculée tous les 8 échantillons internes et
interpolée ; `tanhFast` = 1 − 2/(e^{2x}+1) (2,7 fois plus rapide que `std::tanh` de la glibc).

## Mesures (2026-12-01, cette machine, options de DPF, un cœur, médiane de 7)
- Coût d'une voix (`BENCH=1`) : 3,2 à 5,1 % d'un cœur à 48 kHz (Tok 3,3, Euphoric 5,1) ;
  3,9 à 5,6 % à 96 kHz. Étape 2a (2026-12-02, mesure simultanée avec `02ec043`) : environ +5 %
  relatifs (de 0 à +11 % selon le préréglage, ordre du bruit de la mesure). En mode Rendered : 8 à 26 ms de calcul par kick (une fois par changement).
- Repliement (test 5 : queue stable, écrêtage dur +30 dB, mesure exacte, note calée sur les cases
  de la FFT, bande 0-20 kHz) : **-104 dB** de l'énergie hors harmoniques avec suréchantillonnage,
  -65 dB sans (F = 1).

## Greffon (étape 2b-1)
- Un fil du greffon appelle `KickPlayer::serviceWorker` toutes les 5 ms : il rend les kicks des 16
  dernières notes jouées (`renderKickAndTail`), une fois les réglages stables depuis 30 ms (pas de
  rendus inutiles pendant une automation), et libère ceux qui ne servent plus. Tout changement de
  réglage sauf Mode et Bend invalide le cache ; note pas encore rendue : voix en direct depuis le
  début (mêmes échantillons).
- Monophonique : nouvelle note = nouveau kick ; le précédent s'éteint linéairement **dans la
  latence** (57 échantillons à 48 kHz = 1,2 ms ; 55 à 96 kHz = 0,57 ms ; 47 à 192 kHz = 0,25 ms) :
  il a disparu quand le nouveau sort des filtres de décimation, les deux ne s'additionnent pas
  (décision du 2026-12-02, choix (b)). Avec un fondu de 3 ms, la somme montait jusqu'à +4 dBFS
  pendant moins de 1 ms (Hardcore, presque toute relance pendant un kick). Prix mesuré : la plus
  grande marche du kick qui s'éteint vaut jusqu'à 2,2 fois celles du kick à 48 kHz, 4,3 fois à
  96 kHz, 9,5 fois à 192 kHz (fondu plus court), juste avant l'attaque du nouveau kick ; à écouter.
  Vélocité : gain v/127. CC 123 relâche, CC 120 éteint (même fondu). Molette : voir Bend.
- Préréglages d'usine (programmes de l'hôte) : le son seulement ; Mode, Sustain, Legato,
  Portamento, Bend gardés.
- Paramètres à plage de rapport ≥ 20 (fréquences, Q, temps longs) en logarithmique ; formes et
  Mode, Clipper en listes ; Sustain, Legato en booléens.

## Programme autonome
- `bin/windows/thumpsten.exe` (cible `jack` de DPF, dans `plugin/Makefile`) : un seul fichier,
  sans DLL à joindre (bibliothèques de MinGW liées en statique). Son par WASAPI (périphérique de
  sortie par défaut, mode partagé, à sa fréquence), MIDI par WinMM (toutes les entrées) ; prend
  JACK s'il est installé (`libjack64.dll`). Le clavier à l'écran ou PLAY suffisent sans clavier MIDI.
  Les réglages ne sont pas gardés d'une ouverture à l'autre (pas de projet) : passer par les
  préréglages de l'utilisateur ; thème et clavier sont des préférences, gardés.
- `bin/linux/thumpsten` : JACK s'il tourne (ou PipeWire par sa bibliothèque JACK), sinon **ALSA**
  (son et MIDI). ALSA demande `libasound2-dev` à la construction (installé le 2026-12-02 ; DPF le
  prend d'office) ; le binaire dépend alors de `libasound.so.2`. Sans ces en-têtes : JACK seulement.
  Après l'ajout ou le retrait d'une bibliothèque, effacer `build-linux/Distrho*_JACK.cpp.*` :
  `make` ne recompile pas ces objets de lui-même.
- Vérifié : sous Wine, l'exe s'ouvre, sans erreur de son (JACK absent, WASAPI pris) ; sous Linux sans
  serveur JACK, le programme s'ouvre par ALSA.
- **Entrées MIDI sans JACK** (corrigé le 2026-12-29 ; défaut des versions publiées jusqu'à la 1.3.0) : DPF ne les ouvre que si
  l'interface appelle `requestMIDI()`, fait au lancement (constructeur). Toutes celles présentes alors sont ouvertes ; clavier
  branché après : relancer. Essai : notes par « Midi Through » (`aplaymidi`), sous Linux et par l'exe sous Wine ; Oxygen 61
  abonné. Ses ports de commande (boutons de transport, éditeur) envoient aussi des notes, qui jouaient des
  kicks : les ports HUI et Editor sont sautés, les notes d'un port Mackie reçoivent le statut 0xF5
  (`patches/dpf-standalone-midi-ports.patch`) et deviennent des boutons (`plugin/Transport.hpp`, idée de l'utilisateur) : lecture 94 et
  stop 93 pour PLAY, 46 / 47 (ou 91 / 92) pour le préréglage précédent / suivant ; enregistrement 95 sans effet. Relevé sur l'Oxygen 61. Sous
  Windows, les ports secondaires s'appellent souvent « MIDIIN2 (…) » : non reconnus, à voir sur une vraie machine.
  Une note jouée avant le lancement attend dans le clavier et arrive à l'ouverture du port : les notes des 0,3 premières
  secondes sont ignorées, dans le programme autonome seulement (`fNotesIgnored`).

## Version mobile
- Page web (moteur en WebAssembly, interface tactile), faite le 2026-12-04 (session 93) : **abandonnée** le
  2026-12-08 (décision de l'utilisateur), code retiré (`web/` reste dans l'historique git, commit `f47a1ea`).

## Interface (étape 2b-2)
- 1510 × 840 logiques (1240 avant le PUNCH), redimensionnable (proportions gardées). Sections
  numérotées : en haut les sources, 1 BODY (WAVE, hauteur et enveloppe du corps), 2 PUNCH (sélecteurs OSC | WAV et
  S1 | S2 | S3 | OUT | CLIP, puis SINE | TRI | SAW | SQR en OSC, LEVEL, START, END, TIME, DECAY, TONE ; grisé quand LEVEL est au minimum), 3 CLICK,
  4 SUB, puis MOD (MOVES, DEPTH, RATE) et PLAY (MODE RENDERED | LIVE, SUSTAIN, LEGATO, GLIDE, GLIDE
  TIME, PORTAMENTO, BEND : la façon de jouer, hors préréglages) ; au milieu la chaîne 5 STAGE 1 →
  6 SWEEP → 7 STAGE 2 → 8 STAGE 3 (forme en
  sélecteur OFF | SOFT | HARD | FOLD | ASYM, DRIVE, PRE | POST et réponse de l'EQ, un clic l'ouvre) → 9 OUTPUT (CLIP SOFT | HARD,
  niveau de sortie) ; en bas, onglets CURVES | EQ STAGE 1 | 2 | 3 : la réponse d'un EQ, ou le kick à NOTE et ses courbes (forme d'onde
  min/max remplie, hauteur de l'oscillateur en échelle log, fin de Hold en pointillé, début de la
  queue en direct en tirets en mode Live), le spectre des 200 premières ms de la queue, NOTE, EXPORT WAV (boîte
  d'enregistrement de DPF ; flottant 32 bits, stéréo si le kick l'est, fréquence de l'hôte, latence retirée ; nom
  proposé « Thumpsten <préréglage> <note>.wav »), et, dans le programme autonome seulement, TEMPO et PLAY (la note en
  boucle, un kick par temps).
- Le kick affiché est calculé par l'interface avec le moteur (`renderKick`, mêmes échantillons),
  au plus toutes les 60 ms pendant qu'un réglage bouge. Boutons sans effet grisés (étage OFF,
  fréquence et Q de cloche sans gain, balayage à 0, Glide et Release hors Live + Sustain, etc.).
  RELEASE dans PLAY (GLIDE, GLIDE TIME, RELEASE, PORTAMENTO, BEND), « = decay » au minimum ;
  étiquette de PLAY « glide, release: in the presets » (avant : « not in the presets », faux pour
  Glide et Glide time).
- **Enveloppes** dessinées sur le kick (courbe dorée ; 0 en bas, 1 en haut, comme une automation ;
  la longueur du kick en travers ; au-dessus de la courbe, ce qu'elle retire, assombri). Sélecteur
  OUT | BODY | 1 à 6 | MOD dans la colonne de gauche : la courbe éditée ; un point sur celles
  qui font quelque chose ; les autres tracées fines (courbes libres : § « Pour reprendre »). Gestes :
  glisser un point (Maj = fin ; les bouts ne bougent qu'en hauteur), glisser le losange d'un segment
  = tension (vers le haut : il se bombe vers le haut ; losange caché sur un segment plat ou de moins
  de 18 logiques), double-clic = point ajouté, double-clic ou clic droit sur un point = retiré,
  double-clic sur un bout = enveloppe plate, double-clic sur un losange = tension 0 ; date et gain
  du point survolé. Une enveloppe changée compte dans le « * » du
  préréglage.
- En-tête : préréglages (usine puis utilisateur, sauvegarde, suppression, *), A | B et copie (état
  `ab` : `slot=<0|1>;env=<enveloppes>;other=<symbole>:<valeur>,...`, les réglages du son
  seulement), thèmes FORGE
  (sombre, orange de filament) | STEEL (clair), RANDOM (réglages du son ; Clipper et courbes gardés, OUTPUT à sa valeur par défaut). NOTE
  enregistrée avec le projet (état `note`).
- **Clavier à l'écran** (bouton KEYS de l'en-tête) : C0 à C5 sous la fenêtre, qui grandit de 108
  logiques (1510 × 948) et revient à 1510 × 840 replié (contraintes de taille refaites, largeur
  gardée). Touche tenue = note MIDI (`sendNote`), vélocité 40 en haut de la touche à 127 en bas ;
  glisser passe d'une touche à l'autre (nouvelle note puis relâche de l'ancienne : legato en Live) ;
  point sur la touche de NOTE ; NOTE n'est pas changé par le clavier. Montré ou replié : préférence
  de l'utilisateur (`keyboard=0|1` dans `thumpsten.conf`, comme le thème). Couleurs de piano, un peu
  plus sombres en FORGE.
- Commandes : comme Noise Padifier (glisser, Maj = fin, molette, double-clic ou Ctrl+clic =
  défaut, clic droit = saisie) ; bulle d'aide sur chaque commande.
- Vérifié : captures des deux thèmes sous Wine ; EXPORT WAV par un crochet de démonstration
  (`-DTHUMPSTEN_UI_DEMO_EXPORT=\"Z:<chemin>\"`, dossier accentué, `.wav` ajouté) : le fichier
  Windows = `render` à 3e-8 ; validateur VST3 47/47 Linux et Windows avec l'interface.
- Captures : `make -C plugin jack BUILD_DIR_SUFFIX=-demo-<x> DPF_TARGET_DIR=../build-demo-<x>/bin`
  avec les variables MinGW de `build.sh` et `CXXFLAGS="-DTHUMPSTEN_UI_DEMO=<bulle> -DTHUMPSTEN_UI_DEMO_THEME=<0|1>
  -DTHUMPSTEN_UI_DEMO_PRESET=<n> [-DTHUMPSTEN_UI_DEMO_LIVE=1] [-DTHUMPSTEN_UI_DEMO_KEYS=<0|1>]
  [-DTHUMPSTEN_UI_DEMO_PUNCH=<dB>] [-DTHUMPSTEN_UI_DEMO_ENVELOPE='\"out=u:g:t ...|stage1=...\"'
  -DTHUMPSTEN_UI_DEMO_ENVSEL=<0..3>]"`, puis
  `[SIZE=1510x948] tools/capture_ui.sh build-demo-<x>/bin/thumpsten.exe OUT.png` (la fenêtre s'ouvre sur l'écran de l'utilisateur ; bulle
  = numéro de bouton, ou 100 + zone ; -1 : aucune ; en démonstration, le survol ne la change plus).
  `doc/captures/forge_euphoric.png` (-1, 0, 1), `steel_raw_live.png` (26 = RELEASE depuis WAVE, 1, 2, Live, SUB -6,
  ENVSEL 2, ENVELOPE `stage2=0:0.15:0 0.12:0.15:0.6 0.35:1:0 1:1:0|out=0:1:0 0.75:0.8:0.5 1:0:0`) ;
  refaites le 2026-12-08 (1.2.0). `make` ne recompile pas quand seul `CXXFLAGS` change :
  un suffixe neuf par jeu d'options.

## Exemples (`doc/exports/`)
- `Thumpsten Euphoric F1.wav` (refait le 2026-12-02 avec Curve 85 %), `Thumpsten Raw F1.wav` (2026-12-02) : les préréglages d'usine à F1,
  48 kHz, flottant 32 bits, mono, latence retirée, faits par `build/render -p <préréglage> -n 29
  -r 48000` (mêmes échantillons que EXPORT WAV, vérifié à 3e-8). Préréglages **pas encore réglés à
  l'oreille** : à refaire quand ils le seront. Raw est si chaotique (Fold et balayage) que
  `analyse_kick.py` ne trouve plus de hauteur dans sa queue.

## Préréglages
**Kick, Snare, Hihat** (2026-12-09, demande de l'utilisateur) : les préréglages de l'utilisateur du même nom
(`~/.config/thumpsten/presets/`, supprimés ensuite), recopiés tels quels, réglés à l'oreille ; **Kick remplace Default** (rang 0 :
les numéros de programme des autres ne changent pas ; Snare, Hihat à la fin). **Le greffon s'ouvre sur Kick** :
`thumpstenStartValues` (premier préréglage) donne l'état de départ du lecteur et de l'interface, le défaut des
paramètres pour l'hôte (`ranges.def`, fichiers LV2) et le double-clic ; la colonne `def` de la table reste la base
des préréglages d'usine et la valeur d'une clé absente d'un préréglage de l'utilisateur ou d'un jeu A / B (sinon les
préréglages d'avant le punch prendraient le punch de Kick). Tests ajustés pour ces sons qui ne sont pas des kicks
(accord, wet du SUB coupé, grave propre de Snare, corps coupé du Hihat) ; `check_plugin.py` pose les valeurs de base
avant Euphoric ; manuels : colonne « Défaut » = Kick.
**Raw refait** (2026-12-09) : l'ancien n'avait plus de hauteur lisible (Fold et balayage : 773 Hz mesurés à
100 ms, RMS -2,4 dBFS). Pistes écoutées (`build/ecoute_raw/`, non suivi : A_tok, plus distordu, aigus, mouvement) ;
l'utilisateur a retouché S4 et ses valeurs exactes sont reprises (OUTPUT +3,4 dB gardé : **sonie non égalisée,
décision de l'utilisateur** ; Raw est le plus fort, -4,0 LUFS sur 300 ms à F1, médiane des autres -9,7) ; queue juste
(F1 + 17 cents). Test « enveloppe tenue en Sustain » : Raw exclu (sa queue tenue varie d'elle-même d'environ 0,6 dB).
**Raw plus agressif** (2026-12-29, choisi à l'écoute par l'utilisateur parmi `build/raw_agressif/`, non suivi : le 9a) : DRIVE 3 (Fold) sur la
courbe 1, 5 dB pendant le punch, 11 dB dans la queue, passage de 25 à 45 ms ; attaque inchangée, queue environ 1 dB plus forte. Puis, à sa demande, HOLD 180 → 250 ms et LENGTH 498 → 700 ms (points de la courbe recalés). Le fader DRIVE 3
ne bouge donc plus : BOTTOM (punch) et TOP (basse) de la courbe.
**Clap** (2026-12-09) : préréglage de l'utilisateur, en fin de liste, avec son **enveloppe de volume** : les
préréglages d'usine portent désormais des enveloppes (`ThumpstenPreset::envelopes`, texte de
`KickEnvelopes::toString`, `nullptr` : à plat ; `thumpstenPresetEnvelopes`) reprises par `loadProgram`,
l'interface (`applyPreset`, `programLoaded`) et `render` sans `-e` ; test 28 de `test_engine.cpp`.
**Zap reverse, Raw reverse** (2026-12-29, demande de l'utilisateur, publiés en 1.5.0) : en fin de liste,
deux kicks de référence reproduits d'après des mesures (`build/kicks_ref/LISEZMOI.md`, non suivi), retenus par l'utilisateur
à l'écoute, arrondis à quatre chiffres (0,007 dB d'écart ; à trois, 0,6 dB sur Zap reverse). À jouer vers F1 ; le tok de Raw
reverse (PUNCH, 266 Hz en F1) suit la note (`punch_track`). HOLD de Raw reverse finit au sommet de la basse (340 ms : le Sustain la tient là, -3 dB stables) ; la chute
de DECAY (1500 ms) est compensée dans la courbe BODY. Retouches de l'utilisateur : OUTPUT -4 dB, points presque alignés des courbes
retirés (moins de 10° à l'écran), aucun point de BODY entre 460 ms et la fin (sans la remontée de la basse vers 600 ms de la référence). DRY et WET de SUB détachés de la courbe 3
(leurs faders ne bougeaient plus) ; du grave dans le tok : BODY de 0,7 à 0 sous le punch (200 Hz vers la note en 25 ms), cloche 2 de l'étage 3
à 266 Hz, +4 dB (30-150 Hz : -44 à -11 dB ; basse inchangée).
**Euphoric reverse** (même jour, même demande) : Euphoric à l'identique jusqu'à 105 ms, creux à 140 ms, basse triangle et scie au sommet
de 240 à 340 ms (HOLD), 2 dB sous le kick ; posé d'après des mesures. Raw reverse et Euphoric reverse validés par l'utilisateur (2026-12-29).
**Euphoric modifié** (même jour, même demande ; le reverse aussi, même début) : DRIVE 2 de 9 à 16 dB, punch en bruit blanc (-4 dB, 150 ms, vers OUT) ;
niveau et grave inchangés, aigus de l'attaque +2 dB, de la queue +13 dB. Projets et préréglages enregistrés : inchangés. Les figures
des manuels (`doc/figures.py`) et la capture `forge_euphoric.png` emploient Euphoric : à refaire s'il change.
**Écrire un préréglage à courbes** (appris le 2026-12-29) :
- HOLD finit au sommet de ce que le Sustain doit tenir (pour une basse inversée : la basse) : le temps des courbes s'y fige. L'échec du test
  « envelope held with the sustain » signale ce défaut : corriger le préréglage, pas le test. DECAY part alors plus tôt : compenser dans BODY.
- Les points sont des fractions de LENGTH : recaler ceux qui tombent à un instant précis quand LENGTH change (Raw : 25 et 45 ms).
- Un réglage attaché à une courbe ne répond plus à son bouton : ne pas attacher ce que l'utilisateur voudra doser (faders de SUB).
- Peu de points : l'utilisateur fait retirer ceux qui sont presque alignés.
- Mettre à jour le nombre de préréglages à enveloppes (test 28), et les valeurs d'Euphoric recopiées dans `tools/check_plugin.py`.
`test_user_presets` lancé à la main écrit dans le vrai dossier des préréglages : toujours avec un `HOME` temporaire, comme `build.sh`.
**Punch NOISE** (2026-12-09, demande de l'utilisateur) : 5e forme du punch (`punch_wave` 4, `kPunchNoise` ;
plage du paramètre 0-3 → 0-4 : une automation enregistrée de `punch_wave` change de sens dans l'hôte) ; bruit
blanc à son propre générateur (le clic inchangé), passe-bas de Butterworth d'ordre 4 à la bande de l'hôte (comme le
clic), gain sqrt(fi / 2 bande) : même niveau efficace à 44,1, 48, 96 kHz (test 29) ; START, END, TIME grisés.
Kicks d'avant identiques au bit (77 rendus contre le moteur de `HEAD`). Écoute : `build/ecoute_punch_bruit/`.
Euphoric, Hardcore, Tok, Clean sub (et Deep, Crunch : § « Pour reprendre ») : posés d'après des recettes, **pas réglés à
l'oreille** (Euphoric : Curve 85 %, demande de l'utilisateur du 2026-12-02 ; PUNCH coupé partout, sauf dans Euphoric depuis la 1.5.0) ; le Glide d'Euphoric (-1) et de l'ancien Raw (-3) ne joue plus qu'en Sustain (leur rendu a
changé à l'étape 2a, les autres sont identiques au bit) (l'ancien Raw, Fold + balayage, était très chaotique : refait). À reprendre à l'étape 2, avec l'outil
d'analyse sur des kicks de référence fournis par l'utilisateur.

## Logo

`doc/logo/` : `logo.svg` (icône carrée 512 × 512, sans texte) et `logo_512.png`, `logo_256.png`,
`logo_64.png` ; forme d'onde d'un kick (attaque dense, queue lente) et courbe de hauteur en bleu, couleurs du thème FORGE. Validé le 2026-12-12. Refait par `../logos/faire_logos.py DOSSIER` (hors
dépôt, commun aux quatre greffons ; PNG par `inkscape logo.svg -o logo_512.png -w 512`). Pas encore employé
(README, installateur, page de l'organisation).

## Pour reprendre
- **Release `v1.5.0` publiée** (2026-12-29, demande de l'utilisateur ; étiquette annotée sur `9af9c1c`, poussée ; même procédure ; fichiers
  `build/release/1.5.0/`, notes `notes-1.5.0.md`, non suivis ; release `v1.4.0` retirée, étiquette gardée ; seule release : `v1.5.0`). Contenu :
  trois préréglages « reverse », Raw et Euphoric retouchés, bouton NOTE du punch, repères « tail » et « sustain », RANDOM étendu. Tests 1429 + 239 en
  deux jeux d'options, contrôle CLAP, validateur 47/47 Linux et Windows, installateur et désinstallation sous Wine (préfixe neuf). Pas ouvert dans
  un vrai hôte. Captures faites sous Linux avec Xephyr (`../outils_essais/LISEZMOI.md`), sans passer par l'écran de l'utilisateur : cible `jack`,
  mêmes options qu'en 1.4.0 avec LIVE 1 aussi pour `forge_euphoric.png` et DRIVE 2 de 9 à 18. Suffixe de compilation neuf à chaque fois :
  `dpf/build-demo-*` garde les objets Windows des anciennes captures. Scripts hors dépôt : `../outils_essais/tests_thumpsten.sh` (tous les tests en
  parallèle et la compilation Linux) et `capture_xephyr.sh`. Prochaine version : 1.5.1 pour un défaut, 1.6.0 pour un ajout ; idées dans `../../EN_ATTENTE.md`.
- **Punch qui suit la note** (2026-12-29, demande de l'utilisateur ; publié en 1.5.0) : paramètre `punch_track` (0 par défaut), en fin
  de liste (**le rang de `tempo` et des sorties recule encore de 1** depuis la 1.4.0) ; bouton NOTE à droite des formes
  d'onde du punch. START et END sont alors ceux entendus en F1 (`kPunchTrackNote`), multipliés par note / F1 ; ni TUNE, ni glide, ni legato, ni bend ;
  sans effet sur NOISE et WAV (hauteur du sample : écartée). Coupé : kicks identiques au bit (84 rendus, 14 préréglages, 3 notes, 2 fréquences).
  Allumé dans Raw reverse, inchangé en F1. RANDOM le tire.
- **Repère du sustain** (même jour, même demande) : la ligne pointillée de la fin de HOLD, sur le graphique CURVES, prend la couleur
  des courbes et se nomme « sustain » en Live avec SUSTAIN ; sinon elle reste sans nom (« hold » retiré à sa demande). « tail » a le même trait et le même nom sur fond (`marker`). Vu dans les deux thèmes (Xephyr) ; bouton NOTE essayé à la souris.
  Après un nouveau paramètre : recompiler `build/clap_host` avant `check_plugin.py` (`build.sh` le fait).
- **RANDOM avec les réglages de la 1.4.0** (2026-12-29, demande de l'utilisateur ; publié en 1.5.0) :
  tire aussi les cloches 2 à 4, PRE | POST et DEPTH de MOD ; OUTPUT reste toujours à sa valeur par défaut (celle du
  double-clic, −1 dB : `thumpstenStartValue`). Clipper, façon de jouer, courbes et réglages attachés à MOD gardés : une
  courbe attachée à OUTPUT le déplace donc encore. 400 tirages rendus en F1, avant puis après : RMS médian −15,6 puis
  −7,2 dB (surtout OUTPUT, qui descendait à −24 dB, et les cloches), aucun kick sous −30 dB de crête.
- **Release `v1.4.0` publiée** (2026-12-29, demande de l'utilisateur ; étiquette annotée sur `b475365`, poussée ; même
  procédure ; fichiers `build/release/1.4.0/`, notes `notes-1.4.0.md`, non suivis ; release `v1.3.0` retirée, étiquette
  gardée ; seule release : `v1.4.0`). Contenu : tout ce qui est daté du 2026-12-29 dans ce fichier. Étapes de `build.sh`
  lancées à part, en parallèle (sans avertissement ; tests 1210 + 239 en deux jeux d'options, contrôle CLAP), manuels
  avant `makensis`, validateur 47/47 Linux et Windows. Captures : `forge_euphoric.png` (`UI_DEMO=-1`, thème 0,
  préréglage 1, ENVSEL 1, ENVELOPE `curve1=drive2:6:18,eq2_gain2:0:9@0:0.2:0 0.15:1:-0.4 0.6:0.35:0.3 1:0.1:0`),
  `steel_raw_live.png` (-1, 1, 2, LIVE 1, SUB -6, EQ 1). Pièges : `make` seul ne refait pas les `.ttl` du LV2, donc leur
  numéro (`bash dpf/utils/generate-ttl.sh bin/linux`) ; `validate_vst3.sh` échoue sur le SDK de noise_padifier (cache
  CMake à l'ancien chemin) : lancer ses validateurs déjà compilés (`build-linux/bin/Release/validator`,
  `build-win/bin/validator.exe`) ; `uninstall.exe` lancé sous Wine depuis le dépôt reste sur place, depuis un autre
  dossier tout part (1.3.0 et 1.4.0).
- **Égaliseur des étages** (2026-12-29, demande de l'utilisateur ; publié en 1.4.0) : trois
  cloches de plus par étage (2 à 4 ; la 1 est PEAK), après la distorsion comme les autres filtres ; ses choix : trois
  cloches et pas de plateaux, courbe à la place du kick dans le panneau du bas, position après la distorsion seulement.
  Paramètres `eq<étage>_freq|gain|q<cloche>` (20 Hz-20 kHz, ±24 dB, Q 0,3-10), 27 en fin de liste
  (`thumpstenBellParam`) ; 99 paramètres en tout ; **le rang de `tempo` et des sorties recule de 27** (automation de
  `tempo` dans l'hôte ; à signaler dans les notes de la release). Gain 0 : contournée, kicks identiques au bit (352
  rendus contre `HEAD` : 11 préréglages d'usine et 11 de l'utilisateur, 44,1 à 192 kHz, F1 et C2, tête, queue en direct
  et automation, deux jeux d'options). Suivies par l'automation dans la queue ; MOD ne bouge que PEAK. Étage OFF ou BYP :
  égaliseur contourné aussi. RANDOM les coupait jusqu'à la 1.4.0 ; il les tire depuis (voir plus bas). Coût, les neuf cloches allumées : +18 % (Euphoric), +19 % (Raw) du calcul d'un kick.
  `-ffast-math` : appeler les cloches à la fin de `Stage::process` changeait l'arrondi de 96 rendus ; l'étage entier
  passe donc par `processWithBells` quand une cloche est allumée.
  Interface : petite courbe dans chaque étage (un clic ouvre la vue), onglets CURVES (KICK jusqu'au 2026-12-29) | EQ STAGE 1 | 2 | 3
  au-dessus du graphique, dans les deux vues (un sélecteur à la place de celui des enveloppes : jugé peu intuitif) ; points L, 1 à 4, H ; courbe par `KickVoice::stageResponse` (les filtres du moteur). Capture :
  `-DTHUMPSTEN_UI_DEMO_EQ=<0..2>` (pose trois cloches). Tests 973 (section 30 : niveau mesuré = courbe à 0,05 dB) + 237,
  contrôle CLAP, captures des deux thèmes vues. Manuels et README à jour (PDF recompilés).
  Restent : gestes à la souris à essayer par l'utilisateur, écoute.
- **Boutons PEAK, LOW CUT et HIGH CUT retirés des étages** (2026-12-29, demandes de l'utilisateur ; publié en 1.4.0) : la vue
  EQ les règle (cloche 1, points L et H ; paramètres `peak_freq1`, `low_cut1`… inchangés : préréglages, automation,
  MOD). Un étage n'a plus que sa forme, DRIVE et la réponse de son EQ (`drawEqButton`, `drawResponse` commune avec la vue
  EQ) ; un clic l'ouvre : le bouton EQ du titre a disparu.
  Deuxième ligne resserrée (`kChainH` 196 au lieu de 272 ; sortie sur une rangée, sweep sur deux : une seule était « trop
  compressée »), la hauteur gagnée va au graphique du bas (`kWave` 222 au lieu de 146). Essayée puis retirée à sa demande (« inutile ») : une petite vue de la
  fréquence du sweep ; ne plus la proposer.
- **PLAY et TEMPO dans le programme autonome seulement** (2026-12-29, décision de l'utilisateur ; publié en 1.4.0) : retirés de
  l'interface du greffon (`fStandalone`) ; EXPORT WAV passe juste sous NOTE. Le paramètre `tempo` reste dans la liste de
  l'hôte (rangs des paramètres) mais n'y sert plus. Capture de la vue du greffon : `-DTHUMPSTEN_UI_DEMO_PLUGIN`. Un arrêt de
  PLAY à la perte du focus avait été écrit et essayé dans Ardour (il marchait), puis abandonné pour ce retrait.
- **Spectre derrière l'EQ** (2026-12-29, demande de l'utilisateur ; publié en 1.4.0) : queue du kick à la sortie de l'étage affiché, EQ
  compris, sans la suite (`computeStageSpectrum` : étages suivants OFF, sweep muet pour l'étage 1, sub, sortie et clipper neutres).
- **MOD attaché à des réglages** (2026-12-29, idée de l'utilisateur ; publié en 1.4.0) : comme une courbe libre
  (`CurveLink::curve == kEnvMod`, même panneau, BOTTOM et TOP), mais en sinus à RATE depuis la queue, autour du milieu,
  y compris pendant SUSTAIN (`oscillate`, `setupOscillator`). `mod_amount` (DEPTH, 0 à 100 %, en fin de liste : `tempo` recule de 31
  depuis la 1.3.0). Texte de l'état : `mod=<réglages>`. L'ancien MOD (`mod_target`, `mod_depth`, sans bouton) est encore joué
  pour les projets de la 1.3.0, au bit près ; préréglages et jeux A / B convertis à la lecture (`convertOldModulation`), un
  projet au clic sur le bouton de MOD (pas d'office : l'interface peut recevoir les paramètres avant les courbes).
- **Courbe BODY** (même jour, demande de l'utilisateur ; publié en 1.4.0) : volume du corps avant les étages, à côté de OUT
  (`kEnvBody`, texte `body=`) ; multiplie l'amplitude du corps, donc aussi le DRY du SUB, ni le punch ni le clic.
  Derrière elle : l'enveloppe ATTACK/HOLD/DECAY en tirets (non modifiable là) et le volume obtenu en aplat (`drawBodyAmplitude`).
  Comparaison avec les kicks d'avant : **sans `-ffast-math`** (0 différence sur 132 rendus) ; avec, l'arrondi dépend de l'inlining
  du programme de mesure (3e-8 au plus) : ne pas courir après.
- **EQ des étages PRE | POST** (2026-12-29, demande de l'utilisateur ; publié en 1.4.0) : paramètres `eq1_pre` à `eq3_pre`
  (0 POST, par défaut ; 1 PRE), en fin de liste (le rang de `tempo` recule donc de 30 depuis la 1.3.0) ; tout l'EQ,
  coupures et cloches. `Stage::processPre`, à part : kicks d'avant identiques au bit. Pris au départ du kick (pas suivi
  dans la queue). Sélecteur sous DRIVE ; RANDOM le tire (après la 1.4.0).
- **Clipper toujours actif** (2026-12-29, demande de l'utilisateur ; publié en 1.4.0) : SOFT | HARD, plus de OFF. Une ancienne
  valeur 0 (projet, préréglage, A / B) est lue HARD (`thumpstenAccept`) : mêmes échantillons si le kick restait sous
  0 dBFS. Aucun préréglage d'usine ni de l'utilisateur ne l'employait. Le moteur garde 0 pour les mesures (tests,
  `render clipper=0`, `doc/figures.py`). Une automation VST3 de `clipper` écrite avant change de sens (plage 1 à 2 au
  lieu de 0 à 2) : à signaler dans la release, avec le rang de `tempo`.
- **Courbes libres** (2026-12-29, demandes de l'utilisateur ; publié en 1.4.0, avec l'égaliseur) : six courbes dessinées
  sur le kick, à la place des trois enveloppes de dry/wet ; OUT reste à part. Chacune déplace **autant de réglages
  que l'on veut** (`thumpstenTarget(slot)`, 64) : ceux des étages (dry/wet, DRIVE, LOW CUT, PEAK et cloches 2 à 4, HIGH
  CUT) et 16 du reste du kick (WAVE, TUNE, niveau et TONE du punch, GAIN, END et Q du sweep, dry, wet et coupure du sub,
  MOD, LOW CUT, OUTPUT, WIDTH et ABOVE de la sortie) ; écartés : les temps, les sélecteurs, le clic (fini en quelques
  ms). Un élément éteint au bouton s'allume si sa courbe quitte l'arrêt (`highest`, `KickEnvelopes::range` ; WIDTH :
  `stereo()` reçoit les courbes) ; muet : sa courbe est ignorée. Chaque
  réglage entre **sa valeur en bas et sa valeur en haut** (`CurveLink` ; bas > haut : inversé ; son choix). Un réglage =
  une courbe au plus. Automation intérieure au kick : pré-rendue, donc active en Rendered et dans l'attaque ; elle
  remplace le bouton, automation de l'hôte comprise. Entre bas et haut : en rapport pour les fréquences et les Q,
  linéaire sinon (`thumpstenCurveValue`). Moteur : `attachCurves`, `curveStep` (tous les 8 échantillons internes, sans
  lissage) ; figée par le Sustain, étirée par Release ; étage OFF : ignorée.
  Texte de l'état et des préréglages : `out=…|curve1=<cible>:<bas>:<haut>,<cible>:…@<enveloppe>` (cible sans valeurs :
  toute sa plage) ; l'ancien `stage1=…` est lu comme une courbe attachée à `wet1` (un projet enregistré avec les
  courbes, rouvert dans la 1.3.0, les perd). Kicks d'avant identiques au bit, avec et sans dry/wet dessiné (2 × 352
  rendus, options de DPF).
  Interface : sélecteur OUT | 1 à 6 ; panneau au-dessus du graphique (`drawTargetMenu` : à gauche les réglages à
  attacher, à droite BOTTOM et TOP de chacun), qui reste ouvert pendant qu'on dessine. Un réglage attaché part avec
  TOP = la valeur du bouton (courbe plate : son inchangé). Clic sur un bouton attaché = sa courbe ; vue EQ : réponse au
  début du kick, puis au quart, à la moitié, aux trois quarts, à la fin (de plus en plus pâle).
  Captures : `-DTHUMPSTEN_UI_DEMO_ENVELOPE='\"curve1=…\"'`, `_ENVSEL=<0..6>`, `_TARGETS` (panneau ouvert).
  `moveOther` répète exprès les formules des initialisations : mises en commun, elles changent l'arrondi des kicks sans
  courbe (`-ffast-math`, 80 rendus sur 352).
  Tests 1164 (section 31) + 237. Coût mesuré (calcul d'un kick) : +17 à +21 % pour un réglage
  déplacé, +42 à +59 % pour six, qu'ils partagent une courbe ou non. Restent : gestes à la souris, écoute.
- **Release `v1.3.0` publiée** (2026-12-09, demande de l'utilisateur ; étiquette annotée `v1.3.0`, poussée ; même
  procédure ; fichiers `build/release/1.3.0/`, notes `notes-1.3.0.md`, non suivis ; release `v1.2.0` retirée, étiquette
  gardée ; retirée à la 1.4.0). Contenu : préréglages d'usine Kick (à la place de Default, ouverture du greffon),
  Snare, Hihat, Clap (avec enveloppe), Raw refait, punch NOISE (§ « Préréglages »). `./build.sh` complet (sans
  avertissement ; tests 938 + 237 en deux jeux d'options, contrôle CLAP), validateur 47/47 Linux et Windows (SDK copié
  dans le brouillon), captures refaites (`build-demo-v13a`, `-v13b`, mêmes options qu'en 1.2.0), manuels recompilés
  puis installateur refait (`makensis` seul : `build.sh` l'avait fait avant les manuels), installateur sous Wine (préfixe
  neuf : binaires et manuel identiques à `bin/` et `doc/`, 3 raccourcis, tout retiré par `uninstall.exe /S`). Notes :
  automation de `punch_wave` (plage 0-4), programme 0 = Kick, défauts des paramètres = Kick, ancien Raw perdu. Tout
  changement livré demande un nouveau numéro. Les préréglages de l'utilisateur Kick, Snare, Hihat ont été supprimés (2026-12-09,
  accord de l'utilisateur), puis Clap et Raw S4 : ils doublaient ceux d'usine.
- **Release `v1.2.0` publiée** (2026-12-08, demande de l'utilisateur ; étiquette annotée sur `a4e98a2`, poussée ; même
  procédure ; fichiers `build/release/1.2.0/`, notes `notes-1.2.0.md`, non suivis ; release `v1.1.0` retirée, étiquette
  gardée ; seule release : `v1.2.0`). Contenu : formes d'onde (WAVE, punch OSC | WAV et quatre formes), PLAY en boucle et
  TEMPO. `./build.sh` complet sur `master` propre (sans avertissement ; tests 726 + 237 en deux jeux d'options,
  contrôle CLAP), validateur 47/47 Linux et Windows (SDK copié dans le brouillon), installateur sous Wine (préfixe neuf :
  binaires identiques à `bin/`, 3 raccourcis, tout retiré par `uninstall.exe /S`). Captures refaites (bulle de RELEASE :
  26 depuis WAVE), manuels recompilés (14 pages). Notes : automations de la 1.1.0 décalées ; projet d'hôte de la 1.1.0
  à punch WAV rouvert en dent de scie (pas de migration côté DSP : `punch_wave` 2 = SAW), préréglages de l'utilisateur et
  jeux A/B migrés. Tout changement livré demande un nouveau numéro.
- **Release `v1.1.0` publiée** (2026-12-04, commit `4182508`, même procédure que la 1.0.0 ; fichiers
  `build/release/1.1.0/`, notes `notes-1.1.0.md`, non suivis ; release `v1.0.0` retirée, étiquette gardée). Tout
  changement livré demande un nouveau numéro. Contenu ci-dessous.
- **Punch WAV** (2026-12-04) : **punch tiré d'un fichier WAV** (K-D2, demande de
  l'utilisateur), troisième forme de PUNCH (SINE | TRI | WAV ; `punch_wave` = 2). 0,3 s gardées à partir
  du premier son (-50 dB), mono ou stéréo (`PWAV2`), 48 kHz et 16 bits au plus, crête à LEVEL ; le contenu (pas le chemin) est
  enregistré : état DPF `punch` (< 40 ko), ligne `punch=` des préréglages de l'utilisateur, jeu A/B
  inactif (`;punch=`), seulement si la forme est WAV. Un préréglage dont la forme n'est pas WAV laisse
  l'échantillon chargé. LEVEL, DECAY (maximum : aucun déclin), TONE et le point d'insertion agissent ; START, END, TIME
  sans effet. Charger un fichier passe la forme à WAV, et LEVEL à -6 dB s'il était coupé. Les
  échantillons donnés au greffon sont gardés jusqu'à `activate()` (les voix ont un simple pointeur).
  Kicks sans échantillon **identiques au bit** à ceux de la 1.0.0 (6 préréglages, 44,1 à 192 kHz, deux
  jeux d'options). Seule différence : une automation VST3 de `punch_wave` écrite avec la 1.0.0 (valeur
  normalisée) donne WAV au lieu de TRI. Tests 438 + 75, essai par l'hôte CLAP (`clap_host -p`),
  validateur 47/47 Linux et Windows, captures sous Wine. `render -w FICHIER.wav` ; capture :
  `-DTHUMPSTEN_UI_DEMO_PUNCHWAV='\"Z:<chemin>\"'`. Restent : écoute, boîte de choix du fichier dans un
  vrai hôte, captures refaites le 2026-12-04. Idée : hauteur de l'échantillon réglable.
- **Mute, solo, bypass** (2026-12-04, demande de l'utilisateur, dans la 1.1.0) : `plugin/Listening.hpp` ;
  M | S sur corps (BODY), PUNCH, CLICK, BYP sur SWEEP et les étages, ALL ON dans l'en-tête. Outil d'écoute :
  ni préréglage ni projet ; affichage et EXPORT WAV suivent (nom du fichier complété). État DPF `listen` :
  l'interface l'envoie précédé de « ! », le greffon ignore un texte sans « ! » (relu d'un projet). Un kick
  qui sonne n'est pas touché (au coup suivant). `render -m`, `clap_host -m`. Non manié à la souris.
- **CLIPPER OFF | SOFT | HARD** (même jour, même demande) : HARD = écrêtage franc à 0 dBFS, à la fréquence
  interne (repliement -95 dB) ; SOFT = l'ancien, kicks identiques au bit. Comme pour `punch_wave`, une
  automation VST3 de `clipper` écrite avec la 1.0.0 (oui) donne HARD.
- **SHIFT** du punch WAV (même jour, même demande ; paramètre `punch_shift`, ±100 ms, ajouté **en fin de liste** :
  les hôtes connaissent les paramètres par leur rang) : négatif, début du sample coupé (fondu d'entrée de
  0,5 ms) ; positif, retardé ; bouton à la place de TIME en mode WAV. À 0 : inchangé.
- **Point d'insertion du punch** S1 | S2 | S3 | OUT | CLIP au lieu de PRE | POST (même jour, même demande) :
  `punch_route` 0 = S1 (PRE) et 1 = OUT (POST) comme en 1.0.0, puis 2 = S2, 3 = S3, 4 = CLIP (après LOW CUT
  et l'enveloppe OUT ; OUTPUT s'applique) ; l'ordre de l'interface est dans `kRouteOrder`. Une automation
  VST3 écrite avec la 1.0.0 (POST) donne CLIP. Anciens kicks identiques au bit.
- **SUB** (même jour, idée acceptée par l'utilisateur) : sous SPLIT, deux faders, DRY (le corps sans distorsion) et WET (le grave distordu) ; au-dessus,
  la sortie de l'étage 3 (Linkwitz-Riley 24 dB/octave, les deux côtés en phase : pas de creux, vérifié sur les
  8 préréglages). Paramètres `sub_dry` (minimum : coupé), `sub_wet` (DRY coupé et WET à 0 dB : aucune séparation ; ils remplacent LEVEL, trompeur : le grave disparaissait dès qu'on quittait le minimum), `sub_split`, en fin de liste ; non
  suivis par l'automation pendant la queue. Section dans la rangée du haut, après CLICK ; OUTPUT en bout de chaîne, en bas à droite (demande), M | S
  comme les autres sources. `splitSub()` hors ligne : sinon l'arrondi de `-ffast-math` changeait sur 23
  échantillons. Coupé dans tous les préréglages. Essais abandonnés : LEVEL seul, puis MIX et GAIN (deux faders : monter DRY ajoute toujours du grave, mesuré sur les 8 préréglages). Idées non faites : hauteur du sample de punch (écartée pour l'instant),
  nouvelle recherche de réglages avec SUB sur les kicks de référence.
- **Point d'insertion du click** (même jour, même demande) : `click_route`, en fin de liste, mêmes valeurs que
  `punch_route` (défaut OUT, comme avant) ; l'énumération s'appelle désormais `ThumpstenRoute` (`kIntoStage1`...).
- **Modulation de la queue** (même jour, même demande) : PEAK FREQ d'un étage (`mod_target`) × 2^(`mod_depth` sin),
  `mod_rate` 0,1-20 Hz, depuis `tailStartSamples`, dans les deux modes ; sans effet si l'étage est coupé ou son
  PEAK GAIN nul (signalé dans sa section). RATE et DEPTH suivis pendant la queue. Ni le drive ni le volume : ils
  donnent le vacillement de hauteur de `test1` (session 88). Section MOD à côté de PLAY, hors de la chaîne
  des traitements et hors de PLAY : elle agit aussi en RENDERED (remarque de l'utilisateur).
- `-ffast-math` : toucher à `internalSample()` change parfois l'arrondi de 23 échantillons sur 9 millions
  (écart 3e-18) ; un code nouveau va dans une fonction `THUMPSTEN_NOINLINE` appelée sous condition.
- **Stéréo** (même jour, demande de l'utilisateur) : `width` et `width_above` (médiums et aigus décalés en phase par des
  passe-tout, ajoutés à gauche, retirés à droite, avant l'écrêteur : somme mono conservée, grave au centre), `click_stereo`
  (autre graine à droite), échantillon de punch stéréo (`PWAV2`, un objet par canal : `PunchSample::channel`). Tout
  passe par deux voix (`KickVoice::setChannel`, `KickVoice::stereo`, `StereoVoice` dans `KickPlayer.hpp`), donc la distorsion
  est stéréo aussi ; une seule voix sinon (kicks d'avant identiques au bit). Coût : 2,7 fois le calcul d'un kick. L'affichage
  reste en mono. Coupé dans tous les préréglages. La signature de `PunchSample::at()` ne change pas : elle décale
  l'arrondi de `-ffast-math`.
- Tests 665 + 88, validateur 47/47 Linux et Windows.
- **Kicks de référence** (2026-12-04 ; `../Hardstyle Kick 1 D2.wav`, `../Hardstyle Kick 8.wav`, jamais publiés) :
  G1 et C2, note atteinte en 140 et 200 ms, plein niveau jusqu'à 400 et 500 ms, -6 dBFS RMS (Euphoric -2),
  queue presque sinusoïdale plus une couche saturée de 300 à 1500 Hz. Réglages cherchés par optimisation
  (CMA-ES, distance de spectrogrammes ; `build/fit_kick/`, non suivi ; 25 min par kick sur 7 cœurs) :
  distance 12,4 (Euphoric) → 3,1 et 3,3. Deux essais par kick dans `build/ecoute_kicks/` (WAV, et
  `.preset` à copier dans le dossier des préréglages) ; l'utilisateur ne distingue pas les essais : le mieux
  mesuré de chaque kick, arrondi et réduit à une vingtaine de réglages, est devenu un **préréglage d'usine**,
  en fin de liste : **Deep** (kick 1, distance 3,17) et **Crunch** (kick 8, 3,37). Queue juste de D1 à F2.
  Les six autres préréglages sont inchangés. Tests avec les huit : 568 + 79.
- **Préréglage d'usine HardBass2014** (2026-12-04, demande de l'utilisateur, **après la 1.1.0, non publié**) :
  kick de « Takin' Off (2014 edit) », médiane de 43 temps de la fin du morceau (mi grave, 400 ms), même recherche
  que Deep et Crunch sur 0-398 ms. Distance 3,56 à la hauteur du morceau (14 cents sous E1), 3,85 à E1
  (Crunch 6,56, Deep 6,95) ; 1,4 dB de moins que le morceau ; résonance étroite vers 82 Hz, kick vérifié de C1 à E2.
  En fin de liste, les huit autres identiques au bit ; tests 726 + 88. Greffons de `bin/` recompilés (numéro 1.1.0 inchangé),
  installateur non refait. Comparaison : `build/ecoute_kicks/HardBass2014_morceau_puis_thumpsten.wav` (jamais
  publiée : extrait du morceau).
  **Retiré des préréglages d'usine le 2026-12-08** (demande de l'utilisateur) : gardé comme préréglage de l'utilisateur
  (`~/.config/thumpsten/presets/HardBass2014.preset`, écrit par `ThumpstenUserPresets::save` depuis les réglages d'usine) ;
  huit préréglages d'usine, comme à la 1.1.0. À la prochaine release : PDF des manuels à recompiler.
- **Sons de batterie inspirés de la 909** (2026-12-08, demande de l'utilisateur ; **préréglages de l'utilisateur**, pas
  d'usine ; « des sons jolis et utilisables », pas une copie de la 909) : `Kick`, `Snare`, `Clap`, `Hihat` dans
  `~/.config/thumpsten/presets/`. Bruit = le clic saturé dans l'étage 2 (tient au-delà de ses 20 ms), corps tué par
  l'étage 1 (passe-haut à 1 kHz, creux à 40 Hz, Decay 10 ms) et Sub wet coupé ; snare : corps propre par Sub dry
  (Tune +24 : 175 Hz joué en F1) et punch triangle 420 → 330 Hz ; clap : trois rafales et la queue dessinées sur
  l'enveloppe de volume, éclairci après écoute (centre spectral 2,3 → 4,6 kHz). Kick : Tune +2 (49 Hz en F1).
  Jugés bons à l'écoute (clap avant éclaircissement). **Crash : abandonné** (même jour, décision de l'utilisateur ;
  ne plus proposer). Le moteur n'a pas de bruit long (clic de 20 ms au plus, ≈ 150 ms saturé ; WAV du punch de 0,3 s
  au plus). Essais refusés à l'écoute, tous supprimés : souffle = corps à Tune −12 replié par trois étages en Fold à
  48 dB ; deux versions plus métalliques (modes étroits après le dernier fold ; raies d'un fold à Tune +24 sous le
  souffle) ; hybride d'après `drums/crash02.ogg` de LMMS (tête de 0,3 s en WAV du punch, queue de souffle ajustée sur
  son spectre et son niveau). Scripts et écoute des quatre sons gardés : `build/ecoute_909/` (non suivi ;
  `presets.py`, `save.cpp` réécrit les préréglages).
- **PLAY en boucle, TEMPO** (2026-12-04, demande de l'utilisateur, **publié dans la 1.2.0** ; boutons retirés du greffon à
  la 1.4.0, le moteur de la boucle reste) :
  PLAY joue NOTE en boucle, un kick par noire, jusqu'au clic suivant (même fenêtre fermée) ; tempo réglable
  (40-400 BPM, 150 par défaut) ou celui de l'hôte s'il en donne un (affiché dans TEMPO, alors grisé ; pas de bouton HOST, décision). Hôte en lecture :
  kicks sur ses temps ; sinon premier kick immédiat. Touche tenue 3/4 de temps (Sustain entendu tenu puis relâché).
  Boucle dans le DSP (`plugin/KickLoop.hpp`, état `loop` jamais enregistré) ; paramètre `tempo`
  enregistré avec le projet, après le niveau de sortie (moteur et préréglages ne les voient pas) ; 72 paramètres.
  Tests du lecteur 237, `check_plugin.py` (mêmes échantillons que les notes envoyées en MIDI), validateur VST3
  47/47 Linux et Windows ; clics et boucle non essayés dans un vrai hôte. Greffons de `bin/` recompilés, installateur
  non refait ; captures et PDF des manuels à refaire à la prochaine release.
- **Formes d'onde** (2026-12-08, demande de l'utilisateur, **publiées dans la 1.2.0**) : bouton **WAVE** du corps
  (paramètre `wave`, 0-3 continu : sinus, triangle, dent de scie, carré ; entre deux nœuds, fondu linéaire des deux
  voisines ; affichage « tri>saw 40% ») à la place de l'étiquette PITCH ; toutes partent de zéro en montant, fondamentale
  en phase avec le sinus ; dent de scie et carré limités en bande par polyBLEP (`waveSample`, `polyBlep` dans
  `KickEngine.hpp`), triangle naïf comme celui du punch ; **SUB DRY garde la sinusoïde**. **PUNCH** : `punch_source`
  (OSC | WAV) et `punch_wave` (SINE | TRI | SAW | SQR, montré en OSC seulement) au lieu de SINE | TRI | WAV ; seconde
  ligne de sélecteurs, rangées de boutons de PUNCH, CLICK et MOD descendues de 12 px (`kRowPa` 180). Paramètres
  **insérés à leur place** (`wave` avant `tune`, `punch_source` avant `punch_wave`) : rangs décalés, accepté par
  l'utilisateur (aucune automation de Thumpsten dans ses morceaux) ; préréglages de l'utilisateur et jeux A/B écrits
  avant (sans `punch_source`) : `punch_wave` 2 lu comme le sample. Wave 0 : kicks identiques au bit (92 rendus contre
  `HEAD` : 8 préréglages d'usine et 15 de l'utilisateur, Rendered et Live, F1 et F2, options strictes et de DPF).
  Tests 726 + 237 (section 27 : formes, phase de la fondamentale, repliement -97, -99, -95 dB à 703 Hz, sub en sinus,
  préréglages à Wave 0,5 à 3 ; punch en dent de scie et carré : +0,8 dB de dépassement des fronts, +2 à 3 dB par le
  coupe-bas de sortie en OUT) ; préréglages de l'utilisateur (migration) ; contrôle CLAP de bout en bout ; validateur
  VST3 47/47 Linux et Windows (SDK copié dans le brouillon : les dossiers de `noise_padifier_vst3/build/vst3val` sont
  configurés à l'ancien chemin) ; captures FORGE (OSC) et STEEL (WAV) sous Wine vues, pas refaites dans `doc/captures/`.
  Manuels FR/EN à jour (PDF recompilés, captures anciennes). À écouter.
- **Cowbell et Bell** (2026-12-08) : essayés (corps + punch : deux carrés 554/800 Hz façon 808 ; deux sinus 1:1,4 repliés
  par un Fold, choc inharmonique de 0,3 s seulement, le punch s'éteignant en 0,5 s au plus) : **refusés à l'écoute**,
  supprimés.
- **Rang de `tempo`** : il vient après le niveau de sortie, donc après tous les réglages du son ; en ajouter un (en fin de
  `kParamCount`) décale son rang, et les automations VST3 de `tempo` avec lui. Décalé de deux par les formes d'onde
  (accepté) ; à garder en tête pour les ajouts qui suivront la prochaine release.
- **Suite** : écoute (stéréo, SUB, MOD, punch WAV ; préréglages d'usine), essai dans un vrai hôte (clics, boucle de PLAY et tempo de l'hôte,
  boîtes de fichiers, clavier à l'écran par `sendNote`, redimensionnement et repli du clavier,
  automation en Live), programme autonome et installateur sur un vrai Windows. L'utilisateur a essayé les
  binaires de la 1.1.0 avant la publication (« excellent »), sans dire sous quelle forme. Par moi : validateur,
  `clap_host` et captures sous Wine seulement.
- **Compatibilité depuis la 1.1.0** : `sub_*`, `click_*`, `mod_*`, `width*` sont publiés, leur rang, leur symbole et
  leurs bornes ne changent plus ; un paramètre nouveau va en fin de liste.
- **Sortie : Clipper seul** (décision du 2026-12-02, K-D11) : maximiseur de Brimstone et compresseur
  écartés, à ne plus proposer (mesure : à sonie égale, le maximiseur distord plus que monter OUTPUT).
- **Distorsions** (décision du 2026-12-05, K-D14) : bit crusher, courbe de transfert dessinée et affichage des
  courbes de distorsion écartés, à ne plus proposer (l'affichage demanderait aussi celui des filtres).
- **Enveloppes faites** (2026-12-02 : volume de la sortie, dry/wet des trois étages) : vues sous
  Wine (captures), pas maniées à la souris (glisser, double-clic, clic droit, sélecteur à essayer
  dans un vrai hôte) ; à écouter. Proposés sans décision : enveloppes calculées tous les
  8 échantillons internes (quatre enveloppes courbées : +9 à +15 %), Length au tempo de l'hôte.
- **RELEASE fait** (2026-12-02) : à écouter sur `test1` (Live, Sustain) ; préréglages d'usine au
  minimum (inchangés) ; coût non mesuré (un test par échantillon interne).
- Fondu du kick coupé (dans la latence) : à juger à l'usage (décision du 2026-12-02). Pistes si
  gênant : fondu en cosinus, durée réglable. Écartés : une ADSR (n'agit pas à la relance), la
  relance dans la même voix (le kick ne serait plus identique à chaque coup, cache inutile).
- **PUNCH fait** (2026-12-02) : à écouter, réglages par défaut (2 kHz → 150 Hz, 6 ms, 40 ms) et
  place dans les préréglages à régler à l'oreille ; coût non mesuré (`BENCH=1`, préréglages sans
  punch). Punch en WAV importé (K-D2) ensuite.
- **Release `v1.0.0`** (2026-12-02, commit `bd97e40`, étiquette annotée `v1.0.0` poussée ; dépôt
  passé public par `gh repo edit --visibility public`, accord de l'utilisateur) : `./build.sh`
  complet sur `master` propre (sans avertissement, tests 408 + 65 ; validateur 47/47 Linux et
  Windows sur les mêmes binaires) ; fichiers dans `build/release/1.0.0/` (non suivi) : installateur,
  `Thumpsten-1.0.0-windows.zip` (VST3, CLAP, `thumpsten.exe`) et
  `Thumpsten-1.0.0-linux-x86_64.tar.gz` (VST3, CLAP, LV2, `thumpsten`), chacun dans un dossier
  de même nom avec `COPYING`, `THIRD_PARTY_LICENSES.txt` et les deux manuels, et les manuels
  seuls ; notes en anglais `build/release/notes-1.0.0.md` ; `/usr/bin/gh release create`.
  Installateur sous Wine (préfixe neuf `build/wine_inst100`, `/S`) : binaires identiques à `bin/`,
  raccourcis posés, tout retiré par `uninstall.exe /S`. Page de l'organisation
  (`../org_github_profile/`) : ligne Thumpsten ajoutée (`d7de1a9`, poussé). Prochaines releases :
  même procédure, nouveau numéro, seule la dernière release gardée (règle des autres greffons).
- Gate rythmique de la queue : écartée (décision du 2026-12-02), ne plus la proposer.
- Dépôt git `master`, distant **public** `git@github.com:tterraz-vibe-audio/thumpsten.git` (`origin` ; créé privé le 2026-12-02, public à la release `v1.0.0` ; le `gh` de la machine n'a pas l'option `--accept-visibility-change-consequences`).

## Étape 3 (2026-12-02)
- Version **1.0.0** (`getVersion`, installateur, manuels).
- **ATTACK** jusqu'à 200 ms (avant 20 ms ; demande de l'utilisateur), course du bouton au carré
  dans l'interface (milieu = 50 ms) ; kicks d'avant inchangés (valeurs en ms) ; test 17.
- **Installateur** (`installer/thumpsten.nsi`, sur le modèle de Noise Padifier) : VST3
  (obligatoire), CLAP, **programme autonome** (`C:\Program Files\Thumpsten\thumpsten.exe`,
  raccourci du menu Démarrer ; décision du 2026-12-02), manuels FR/EN (raccourcis) ; licence et
  notice des tiers à côté. Vérifié sous Wine (`build/wineprefix`, `/S`) : fichiers et raccourcis
  posés, tout retiré par `uninstall.exe /S`.
- **Manuels** `doc/manuel.pdf`, `doc/manual.pdf` (12 pages chacun, pdflatex ×3 sans
  avertissement) : présentation, installation, prise en main, interface, tous les réglages
  (tableaux), modes, préréglages, algorithme (schéma TikZ, lois), conseils, fichiers, limites,
  crédits ; figures par `doc/figures.py` (le moteur par `build/render`).
- **`THIRD_PARTY_LICENSES.txt`** : celui de Noise Padifier sans pffft, plus RtAudio et RtMidi
  (compilés dans le programme autonome, `dpf/distrho/src/jackbridge/`) et les en-têtes LV2.
- Validateur VST3 47/47 Linux et Windows (2026-12-02, PUNCH compris ; deux messages d'assertion
  de DPF affichés pendant la validation, `rindex < fVst3ParameterCount` et `outparamsptr !=
  nullptr`, sans échec ; non vérifié s'ils existaient avant).

