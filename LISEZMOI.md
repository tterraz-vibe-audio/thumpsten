# Thumpsten

Générateur de kicks (hardstyle en particulier), instrument VST3/CLAP prévu pour Windows et Linux
(LV2 sous Linux), même structure que Brimstone, Tinplate et Noise Padifier. Nom : *thump* +
*tungsten*. Étude et décisions : `../ETUDE_KICK_HARDSTYLE.md`. **Licence : GPL 3 ou ultérieure**
(`COPYING`).

**État : étape 1 faite** (moteur, tests, outils ; 2026-12-01) ; **étape 2a faite** (2026-12-02 :
legato, Glide de la tenue, automation dans la queue) ; **étape 2b-1 faite** (2026-12-02 : greffon
DPF VST3/CLAP Windows et Linux, LV2 Linux, MIDI, cache des kicks, **sans interface propre** :
réglages génériques de l'hôte ; validateur VST3 47/47 Linux et Windows). Restent l'interface
(2b-2), les préréglages à l'oreille, l'installateur (étape 3).

## Fichiers
- `plugin/ThumpstenParams.hpp` : paramètres (symbole, nom, unité, bornes, défaut), formes de
  distorsion, préréglages d'usine (défauts + réglages donnés).
- `plugin/KickEngine.hpp` : le moteur (en-tête seul) : `KickVoice` (une voix, `start`, `release`,
  `process`, `setBend`, `setNote`, `setLiveParams`), `renderKick` (le kick entier dans un tampon),
  `renderKickAndTail` (de plus, la voix copiée au début de la queue). Chaîne et lois détaillées dans
  l'en-tête.
- `tests/test_engine.cpp` : 266 vérifications (liste en tête du fichier) ; `tests/bench_cpu.cpp` :
  coût par préréglage.
- `plugin/KickPlayer.hpp` : le lecteur, hors DPF : notes MIDI → kicks (modes, legato, fondu de
  3 ms), cache des kicks par note rendu par un fil, échanges sans verrou (en-tête du fichier).
- `plugin/ThumpstenPlugin.cpp`, `DistrhoPluginInfo.h`, `Makefile` : le greffon DPF (instrument,
  `Instrument|Drum`, sortie stéréo = le kick mono sur les deux canaux, latence déclarée, 49
  paramètres : ceux de `ThumpstenParams.hpp` dans le même ordre + niveau de sortie).
- `tests/test_player.cpp` : 49 vérifications du lecteur (liste en tête ; aucune allocation dans
  `process()`, `operator new` compté).
- `tools/clap_host.cpp` → `build/clap_host` : hôte CLAP minimal (notes, réglages datés, WAV) ;
  `tools/check_plugin.py` : le greffon Linux joue le kick de `render` (à 1e-6), lancé par
  `build.sh` ; `tools/validate_vst3.sh` : validateur VST3 de Steinberg (SDK déjà dans
  `../noise_padifier_vst3/build/vst3val`).
- `tools/render.cpp` → `build/render` : kick en WAV (flottant 32 bits, mono).
  `render -l` liste paramètres et préréglages ; `render -p Raw -n 31 drive1=30 kick.wav` ;
  mode Live tel que le joue le greffon : `-s 900` (Sustain, touche tenue 900 ms), `-b 12@500`
  (Bend de +12 demi-tons à partir de 500 ms), `-g 36@700` (legato vers la note 36 à 700 ms),
  `-a high_cut2=800@400` (automation à 400 ms) ; `-b`, `-g`, `-a` répétables.
- `tools/analyse_kick.py` (K-D6) : hauteur dans le temps (passages par zéro et YIN), niveau RMS,
  spectre de la queue, harmoniques, spectrogrammes ; plusieurs fichiers superposés
  (`analyse_kick.py ref.wav rendu.wav -o fig.png --tail 100 300`). Lit les WAV PCM 16/24/32 bits et
  flottants.
- `build.sh` : tests (options strictes, puis celles de DPF : `-O3 -ffast-math`, C++11), outils,
  greffon Windows (`bin/windows/`) et Linux (`bin/linux/`), essai de bout en bout ;
  `./build.sh tests` : tests et outils seuls ; `BENCH=1 ./build.sh` ajoute le coût des
  préréglages. DPF : même version et même correctif (`patches/`) que les autres greffons, clone
  dans `dpf/` (ignoré).

## Moteur
Une voix calculée échantillon par échantillon à F fois la fréquence de l'hôte (F = 8 à 44,1 et
48 kHz, 4 à 88,2 et 96 kHz, 2 à 176,4 et 192 kHz ; ≥ 352,8 kHz), ramenée à la fréquence de l'hôte
par des demi-bandes FIR causaux (Kaiser β = 10, 31, 63 et 191 coefficients) : **latence 57
échantillons à 44,1 et 48 kHz** (1,2 ms), 55 à 96 kHz, 47 à 192 kHz.

Chaîne : sinus dont la hauteur tombe de Pitch start à la note (+ Tune), courbe réglable entre une
chute exponentielle en Hz et en octaves (Pitch curve) ; amplitude
Attack (cosinus), Hold, Decay (exponentielle, -60 dB) ; **trois étages de distorsion** (Off, Soft
tanh, Hard, Fold sinusoïdal, Asym tanh biaisé ; Drive ; puis coupe-bas, cloche, coupe-haut) ; entre
les étages 1 et 2, une **cloche résonante balayée** (Sweep) ; + **clic** (bruit sous enveloppe,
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
    ordinaire.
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
    kick, à remettre à 0 par l'utilisateur). Molette MIDI non branchée (décision).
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
`-ffast-math` : `start()` et `process()` ne sont jamais intégrés (`THUMPSTEN_NOINLINE`), sinon le
compilateur arrondit différemment chaque copie ; la voix (sans pointeur) se copie telle quelle.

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
  Vélocité : gain v/127. CC 123 relâche, CC 120 éteint (même fondu). Molette ignorée (décision).
- Préréglages d'usine (programmes de l'hôte) : le son seulement ; Mode, Sustain, Legato,
  Portamento, Bend gardés.
- Paramètres à plage de rapport ≥ 20 (fréquences, Q, temps longs) en logarithmique ; formes et
  Mode en listes ; Clipper, Sustain, Legato en booléens.

## Préréglages
Default, Euphoric, Raw, Hardcore, Tok, Clean sub : posés d'après des recettes, **pas réglés à
l'oreille** ; le Glide d'Euphoric (-1) et de Raw (-3) ne joue plus qu'en Sustain (leur rendu a
changé à l'étape 2a, les autres sont identiques au bit) ; Raw (Fold + balayage) est très chaotique. À reprendre à l'étape 2, avec l'outil
d'analyse sur des kicks de référence fournis par l'utilisateur.

## Pour reprendre
- **Étape 2b-2** : interface NanoVG (`DISTRHO_PLUGIN_HAS_UI` à 1, `Makefile` : `FILES_UI`,
  `lv2_sep`) : forme d'onde et courbe de hauteur (`oscillatorFrequency`), EXPORT WAV, écoute,
  RANDOM, A/B, thème, préférences, préréglages de l'utilisateur (reprendre Noise Padifier) ;
  captures sous Wine ; puis préréglages à l'oreille (kicks de référence de l'utilisateur).
- Non essayé : un vrai hôte (seuls le validateur et `clap_host`).
- **Étape 3** : installateur, manuels FR/EN, dépôt GitHub `tterraz-vibe-audio/thumpsten` (public),
  release.
- Dépôt git local (`master`, sans distant).
