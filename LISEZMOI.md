# Thumpsten

Générateur de kicks (hardstyle en particulier), instrument VST3/CLAP prévu pour Windows et Linux
(LV2 sous Linux), même structure que Brimstone, Tinplate et Noise Padifier. Nom : *thump* +
*tungsten*. Étude et décisions : `../ETUDE_KICK_HARDSTYLE.md`. **Licence : GPL 3 ou ultérieure**
(`COPYING`).

**État : étape 1 faite** (moteur, tests, outils ; 2026-12-01). Pas encore de greffon (étape 2 :
DPF, MIDI, interface, préréglages réglés, validateur) ni d'installateur (étape 3).

## Fichiers
- `plugin/ThumpstenParams.hpp` : paramètres (symbole, nom, unité, bornes, défaut), formes de
  distorsion, préréglages d'usine (défauts + réglages donnés).
- `plugin/KickEngine.hpp` : le moteur (en-tête seul) : `KickVoice` (une voix, `start`, `release`,
  `process`, `setBend`), `renderKick` (le kick entier dans un tampon), `renderKickAndTail` (de plus,
  la voix copiée au début de la queue). Chaîne et lois détaillées dans l'en-tête.
- `tests/test_engine.cpp` : 236 vérifications (liste en tête du fichier) ; `tests/bench_cpu.cpp` :
  coût par préréglage.
- `tools/render.cpp` → `build/render` : kick en WAV (flottant 32 bits, mono).
  `render -l` liste paramètres et préréglages ; `render -p Raw -n 31 drive1=30 kick.wav` ;
  mode Live tel que le joue le greffon : `-s 900` (Sustain, touche tenue 900 ms), `-b 12@500`
  (Bend de +12 demi-tons à partir de 500 ms ; répétable).
- `tools/analyse_kick.py` (K-D6) : hauteur dans le temps (passages par zéro et YIN), niveau RMS,
  spectre de la queue, harmoniques, spectrogrammes ; plusieurs fichiers superposés
  (`analyse_kick.py ref.wav rendu.wav -o fig.png --tail 100 300`). Lit les WAV PCM 16/24/32 bits et
  flottants.
- `build.sh` : tests (options strictes, puis celles de DPF `-O3 -ffast-math`), outils ;
  `BENCH=1 ./build.sh` ajoute le coût des préréglages.

## Moteur
Une voix calculée échantillon par échantillon à F fois la fréquence de l'hôte (F = 8 à 44,1 et
48 kHz, 4 à 88,2 et 96 kHz, 2 à 176,4 et 192 kHz ; ≥ 352,8 kHz), ramenée à la fréquence de l'hôte
par des demi-bandes FIR causaux (Kaiser β = 10, 31, 63 et 191 coefficients) : **latence 57
échantillons à 44,1 et 48 kHz** (1,2 ms), 55 à 96 kHz, 47 à 192 kHz.

Chaîne : sinus dont la hauteur tombe de Pitch start à la note (+ Tune), courbe réglable entre une
chute exponentielle en Hz et en octaves (Pitch curve), puis Glide sur la longueur ; amplitude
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
    temps de l'enveloppe s'arrête : Decay, Glide et le reste de Length partent au relâchement ; chute
    de hauteur, balayage et clic suivent le temps réel). Note relâchée avant la fin de Hold : le kick
    ordinaire. Le glide avance pendant Attack + Hold puis s'arrête : Glide -1 donne une queue tenue
    0,36 demi-ton sous la note pour Euphoric.
  - **Bend** (paramètre, demi-tons ±24, `setBend`) : multiplie la fréquence par 2^(bend/12), lissé
    (constante de temps 5 ms, mis à jour tous les 8 échantillons internes) ; la tête pré-rendue n'est
    pas courbée.

Sans sustain ni bend, les deux modes donnent **les mêmes échantillons au bit près** (test 3), et
tête + queue en direct ceux d'une voix en direct depuis le début (test 11), y compris avec
`-ffast-math` : `start()` et `process()` ne sont jamais intégrés (`THUMPSTEN_NOINLINE`), sinon le
compilateur arrondit différemment chaque copie ; la voix (sans pointeur) se copie telle quelle.

Déterministe (graine fixe du clic) ; `start()` et `process()` n'allouent pas (`start()` refait la
crête du clic quand ses réglages changent, ≤ 1 ms) ; dénormaux mis à zéro pendant `process()`
(état du FPU de l'appelant rendu, test 10). Hauteur calculée tous les 8 échantillons internes et
interpolée ; `tanhFast` = 1 − 2/(e^{2x}+1) (2,7 fois plus rapide que `std::tanh` de la glibc).

## Mesures (2026-12-01, cette machine, options de DPF, un cœur, médiane de 7)
- Coût d'une voix (`BENCH=1`) : 3,2 à 5,1 % d'un cœur à 48 kHz (Tok 3,3, Euphoric 5,1) ;
  3,9 à 5,6 % à 96 kHz. En mode Rendered : 8 à 26 ms de calcul par kick (une fois par changement).
- Repliement (test 5 : queue stable, écrêtage dur +30 dB, mesure exacte, note calée sur les cases
  de la FFT, bande 0-20 kHz) : **-104 dB** de l'énergie hors harmoniques avec suréchantillonnage,
  -65 dB sans (F = 1).

## Préréglages
Default, Euphoric, Raw, Hardcore, Tok, Clean sub : posés d'après des recettes, **pas réglés à
l'oreille** ; Raw (Fold + balayage) est très chaotique. À reprendre à l'étape 2, avec l'outil
d'analyse sur des kicks de référence fournis par l'utilisateur.

## Pour reprendre
- **Étape 2** : greffon DPF instrument (`DISTRHO_PLUGIN_IS_SYNTH`, MIDI, catégorie
  `Instrument|Drum`), latence déclarée (`latencyFor`), modes Rendered/Live, Sustain, Bend (paramètre
  automatisable ; molette de hauteur MIDI à brancher dessus, étendue à décider) ; `RenderedKick` par
  note calculé dans un fil (mécanisme de Noise Padifier) ; note jamais calculée au moment du note-on :
  à décider (calcul dans `run`, une fois, ou voix en direct depuis le début le temps du calcul) ;
  coupure du kick précédent par un fondu de 3 ms ; vélocité = niveau après la voix (K-D4) ;
  automation des autres réglages dans la queue (non faite : `start()` copie les réglages) ; interface (forme
  d'onde et courbe de hauteur, `oscillatorFrequency`, EXPORT WAV, écoute), RANDOM, A/B, thème,
  préférences, préréglages de l'utilisateur ; validateur VST3 Linux et Windows.
- **Étape 3** : installateur, manuels FR/EN, dépôt GitHub `tterraz-vibe-audio/thumpsten` (public),
  release.
- Dépôt git local (`master`, sans distant).
