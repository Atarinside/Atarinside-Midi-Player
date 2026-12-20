# Atarinside Midi Player 1.0

(c) 2026 - Atarinside.com. Licence GNU GPL v2 ou ultérieure.

*English version: [README.md](README.md)*

Lecteur de fichiers MIDI pour Atari ST, STE, Mega STE, TT et Falcon d'origine, avec un synthétiseur branché
sur le port MIDI : Roland MT-32, CM-32L, CM-64, [mt32-pi](https://github.com/dwhinham/mt32-pi), ou tout synthé General MIDI.

<p align="center">
<img src="screenshots/main.png" width="49%" alt="Fenêtre principale et fenêtre des instruments">
<img src="screenshots/karaoke.png" width="49%" alt="Karaoké plein écran">
</p>
<p align="center"><i>Fenêtre principale avec la fenêtre des instruments, et karaoké plein écran avec le vumètre des canaux
(Atari TT, 640×480 en 16 couleurs, émulateur Hatari ; chanson : « À la claire fontaine », traditionnel).</i></p>

La musique est jouée sous interruption : on continue à travailler pendant la lecture, y compris avec l'accessoire.

Deux versions, construites à partir des mêmes sources :
- `AMPLAY.PRG` : programme classique ;
- `AMPLAY.ACC` : accessoire de bureau. Sa fenêtre flotte sur le bureau ou sur un autre programme GEM,
  et la musique continue quand on la ferme.

Au premier lancement, l'interface prend la langue du TOS (anglais si elle n'est pas disponible). Le bouton de la langue (**EN**, **FR**...) ou la touche **L** passe
à la langue suivante ; le choix est mémorisé (voir « Langues »).

## Installation

`AMPLAY.PRG`, `AMPLAY.ACC` et le dossier `AMPLANG` sont dans le dossier `bin/` du dépôt, et téléchargeables
sur la page *Releases*.

**Programme**
1. Copier `AMPLAY.PRG` et le dossier `AMPLANG` (les langues) sur un lecteur **inscriptible** (il y enregistre ses
   réglages et sa liste de lecture), le dossier `AMPLANG` à côté du programme.
2. Le lancer. Si la liste enregistrée n'est pas vide, le premier morceau démarre tout seul.
3. Facultatif : pour lancer un fichier par double-clic, *Options > Installer une application* sur `AMPLAY.PRG`,
   type de document `MID` (puis `KAR`).

**Accessoire**
1. Copier `AMPLAY.ACC` et le dossier `AMPLANG` à la racine du disque de démarrage (par exemple `C:\`), puis redémarrer.
2. L'ouvrir par le menu *Bureau > Midi Player*. À la première ouverture, si la liste n'est pas vide,
   le premier morceau démarre tout seul.
3. Fermer la fenêtre ne coupe pas la musique : utiliser Stop pour l'arrêter.

Les deux versions peuvent être installées en même temps, mais elles ne peuvent pas jouer ensemble
(même port MIDI, même Timer A). Celle qui démarre en second refuse de jouer avec un message.
Arrêter la lecture de l'une suffit pour jouer avec l'autre.

## Premier lancement : le synthétiseur

Au premier lancement sur une machine, une question demande le synthétiseur branché sur le port MIDI :
- **MT-32** : Roland MT-32 (tous modèles), CM-32L, CM-64.
  - Les SysEx sont espacés de 40 ms (indispensable sur le MT-32 de première génération, sans effet gênant sur les autres).
  - Pour un fichier General MIDI, les parties du MT-32 sont mises sur les canaux 1 à 8 (au lieu de 2 à 9).
    Pour un fichier prévu pour le MT-32, l'affectation d'origine est remise.
  - Les instruments General MIDI ne correspondent pas à ceux du MT-32 : un fichier GM est traduit à la volée
    (voir « Traduction GM → MT-32 » plus bas).
- **mt32-pi** : le lecteur bascule tout seul le mt32-pi en mode MT-32 pour un fichier prévu pour le MT-32
  (fichier contenant des SysEx Roland MT-32), et en mode SoundFont (General MIDI) pour les autres. La commande est
  envoyée au début de chaque morceau (environ 0,3 s d'attente), même si le mode a été changé à la main sur le mt32-pi.
- **Autre GM** : tout autre synthé (Roland SC-55, Yamaha MU, clavier General MIDI...).

Le bouton du synthé (ou la touche **Y**) change ce choix à tout moment ; le morceau en cours repart du début.
Il passe par : **GM** → **GM>MT-32** (MT-32, fichiers GM traduits) → **MT-32** (sans traduction) → **mt32-pi** → **GM**.

## Traduction GM → MT-32

Le MT-32 est antérieur au General MIDI : ses sons ne sont pas rangés dans le même ordre, il n'a que 8 parties
plus la batterie, et il comprend certains réglages autrement. Quand un fichier General MIDI part vers un MT-32,
le lecteur le traduit au passage, message par message (le fichier n'est pas modifié, la charge est négligeable) :
- **instruments** : chaque son GM est remplacé par le son MT-32 le plus proche (table de ScummVM, retouchée) ;
- **batterie** : les sons GM absents du MT-32 sont remplacés par le plus proche (cymbales, guiro, wood-block...) ou coupés ;
- **canaux** : les 8 canaux qui jouent le plus de notes vont sur les 8 parties du MT-32. Un canal en trop est ramené
  sur une partie de la même famille d'instruments (ses notes seulement), sinon il est coupé ;
- **panoramique** inversé (le MT-32 l'utilise dans l'autre sens) ;
- **pitch bend** remis à l'échelle (le MT-32 attend 12 demi-tons, le General MIDI en utilise 2 par défaut ;
  le MT-32 ancien ignore le réglage RPN) ;
- les messages que le MT-32 ignore ou qui ralentiraient la lecture sont filtrés (banques, réverbération et chorus par canal,
  SysEx GS/XG/GM).

Elle est active par défaut. **GM>MT-32** sur le bouton du synthé = traduction ; un clic (ou la touche **T**) passe en
**MT-32** = fichier envoyé tel quel. La bascule se fait en cours de lecture, sans relancer le morceau. Un fichier prévu
pour le MT-32 n'est jamais traduit. Avec un mt32-pi, la traduction est inutile : il passe en mode SoundFont General MIDI.

Le résultat reste approché : certains sons GM n'existent pas sur le MT-32, et sa polyphonie est limitée.

**Variante plus fidèle : MTGM.MID de Roland.** Roland a publié en 1993 « MT-32 to General MIDI » : des SysEx qui
remplacent 64 sons du MT-32 par des sons proches du General MIDI, refont la batterie, mettent les parties sur les canaux
1 à 8 et 10 et répartissent la polyphonie. L'archive (`MT-TO-GM.EXE`, programme DOS auto-extractible) se trouve chez Roland
(page en anglais) : [MT-32 to General MIDI](https://www.roland.com/us/support/by_product/all/general_apps_tools/508451ba-ab7a-44bb-979c-a4097dfe1142).
Sous un Windows récent, ce programme ne se lance pas, mais l'archive s'ouvre avec un logiciel de décompression. Le fichier utile est **`MTGM.MID`** (les autres : jeux de batterie seuls et documentation).

Le lecteur ne peut pas le distribuer, mais il l'utilise s'il est copié tel quel à côté du programme (à la racine du disque
de démarrage pour l'accessoire). Il est envoyé une fois, avant le premier fichier GM traduit (environ 15 secondes,
message sur la ligne d'état) ; les instruments et la batterie ne sont alors plus convertis, puisque le MT-32 a le
rangement General MIDI (les canaux, le panoramique et le pitch bend le restent). Il est renvoyé après un changement de
synthé dans le lecteur (le MT-32 l'oublie à l'extinction) et après un fichier prévu pour le MT-32, qui charge ses propres sons.
Le numéro d'unité SysEx du MT-32 doit être 17 (réglage d'usine ; vérification : MASTER VOLUME + SOUND).
Un fichier `GM2MT.SYX` (SysEx bruts F0 ... F7) est aussi accepté à la place de `MTGM.MID`.

## Plusieurs Atari, un seul dossier

Plusieurs Atari peuvent partager le même dossier d'applications (lecteur réseau, CosmosEx...).
- Au premier lancement, chaque machine reçoit un identifiant, écrit dans `AMPLAY.ID` à la racine de son disque de démarrage.
- `AMPLAY.INF`, à côté du programme, contient une section par machine : synthé, volume, langue, position des fenêtres...
- Chaque machine a sa propre liste de lecture : `<identifiant>.M3U`, à côté du programme.
- Si le disque de démarrage est protégé en écriture, la machine est reconnue à son matériel
  (deux machines identiques partagent alors leurs réglages).

L'accessoire enregistre ses réglages et sa liste à la racine du disque de démarrage.

**CosmosEx et partage réseau** : avec le programme d'origine du CosmosEx (version 2019), un dossier de plus
d'environ 75 fichiers sur un partage Samba ne s'ouvre pas toujours (« dossier introuvable ») : le CosmosEx ouvre
chaque fichier pour lire ses attributs DOS et répond trop lentement. Le correctif a été intégré au
[dépôt d'origine](https://github.com/atarijookie/ce-atari/pull/213) le 14/12/2026 ; il est proposé aussi au projet
[cosmosex-redux](https://github.com/planeturban/cosmosex-redux/pull/1). Tant que le CosmosEx n'a pas de version qui
l'inclut, garder des dossiers plus petits. Le même correctif règle un second défaut : en parcourant les dossiers d'un partage (vu sur un TT), le CosmosEx
peut bipper et redémarrer, car il plante quand l'Atari lui demande la suite d'une liste au-delà de sa fin.

## La fenêtre

- **Ligne 1** : « Artiste - Titre » quand le fichier donne l'artiste, sinon le titre (lu dans le fichier), sinon le nom du fichier.
  S'il est trop long, il défile. Un fichier MIDI n'a pas de champ « artiste » : il n'est connu que pour les karaoké
  (.KAR : 1re ligne `@T` = titre, 2e ligne `@T` = artiste) et les .RMI (bloc INFO : INAM titre, IART artiste).
  La liste affiche la même chose.
- **Ligne 2** : paroles des fichiers karaoké (.KAR) ; sinon type du fichier (GM, GS, XG, MT-32), nombre de pistes et nom du fichier.
- **Ligne 3** : état, temps écoulé / durée, numéro du morceau, puis type du morceau en cours (aussi pour les karaokés) :
  `GM>MT-32` (ou `GS>MT-32`, `XG>MT-32`) quand il est traduit pour le MT-32, `MT-32` quand il est fait pour le MT-32
  et joué tel quel, sinon `GM`, `GS` ou `XG`. Un fichier qui ne s'annonce comme rien de particulier compte comme GM.
- **Boutons** : précédent, lecture/pause (un seul bouton), stop, suivant, fenêtre des instruments, karaoké plein écran (micro),
  puis volume (`-` / barre / `+`).
  Le volume a 20 crans ; on peut cliquer directement dans la barre. Il agit sur le volume de chaque canal (contrôleur 7) :
  il fonctionne avec tous les synthés.
- **Aléatoire**, **Rép.** (non / tout / 1 morceau), **synthé** (GM / GM>MT-32 / MT-32 / mt32-pi), **langue** (code de la
  langue en cours, clic = langue suivante), **?** (À propos : version, date, site www.atarinside.com, licence ;
  boutons **Crédits** et **Système** pour le synthé, la machine et l'envoi MIDI).
- **Liste** : clic = sélection, double-clic = lecture. Le morceau en cours est marqué par une flèche,
  un petit micro devant le titre signale un karaoké (paroles trouvées dans le fichier).
  L'ascenseur de la fenêtre fait défiler la liste.
- **+Fich** ajoute un fichier. **+Dos.** ajoute tous les fichiers MIDI d'un dossier, puis ceux de ses sous-dossiers
  (8 niveaux au plus, jusqu'à 300 morceaux) ; choisir n'importe quel fichier du dossier.
  Pour un dossier que la boîte de choix n'arrive pas à ouvrir (très gros dossier), rester dans le dossier parent,
  taper le nom du dossier dans la ligne « Sélection » puis OK : le lecteur lit ce dossier directement.
  Si le dossier n'a pas pu être lu en entier (erreur du système, lecture anormalement longue ou en boucle, liste pleine),
  un message l'indique avec le nombre de fichiers ajoutés.
  **Suppr** retire la ligne sélectionnée. **Vider** vide la liste. **Ouvr.** et **Sauv.** chargent et enregistrent une liste M3U.
- **Hauteur** : la poignée au bout de la rangée du bas règle le nombre de lignes de la liste. Le réglage est mémorisé.

Les titres de la liste sont lus dans les fichiers en tâche de fond, en commençant par les lignes visibles,
puis enregistrés dans la liste : au lancement suivant, ils s'affichent tout de suite.

## Karaoké plein écran

Le bouton au micro (ou la touche **K**) affiche les paroles en plein écran, pour les morceaux qui en ont :
fichiers `.KAR` et fichiers MIDI avec paroles. Il marche aussi sans paroles : l'écran affiche alors le titre,
« Pas de paroles dans ce morceau » (ou « Lecture arrêtée ») et le vumètre.

- En couleur : fond en dégradé bleu nuit / violet, plus clair au centre ; la ligne à chanter est au milieu,
  en blanc, et les mots passent en or au moment de les chanter. Textes avec une ombre portée.
- En monochrome : fond blanc, bandeaux noirs en haut et en bas ; la ligne à chanter est dans un cadre noir
  arrondi, et ses mots passent du gris au blanc au moment de les chanter.
- Les lignes déjà chantées restent au-dessus, atténuées ; les suivantes sont en dessous.
- Au changement de ligne, tout glisse vers le haut en douceur.
- En haut : « Artiste - Titre », temps écoulé / durée et barre de progression. En bas : vumètre des 16 canaux
  (numéro, niveau, instrument ; touche **V**), puis rappel des touches en petits caractères (ou PAUSE).
- Les lignes trop longues pour l'écran sont coupées entre deux mots ; un changement de couplet laisse une ligne vide.
- Quand la liste passe à un morceau sans paroles, l'écran affiche son titre et « Pas de paroles dans ce morceau ».

Touches en plein écran : **Échap**, **Return**, **K** ou un clic pour revenir à la fenêtre ; **Espace** pause ;
flèches gauche / droite (ou **P** / **N**) morceau précédent / suivant ; **+** / **-** volume ; **S** stop ; **V** affiche ou masque le vumètre des 16 canaux sous les paroles
(numéro, niveau, instrument ; réglage gardé dans AMPLAY.INF, `KVU=`). Sur un petit écran (ST basse ou moyenne
résolution), le vumètre ne s'affiche que s'il reste la place pour au moins deux lignes de paroles.

Paroles reconnues :

- `.KAR` (« Soft Karaoke ») : paroles en événements texte ; `/` = nouvelle ligne, `\` = nouveau couplet ;
- fichiers MIDI avec paroles (méta-événement « Lyric ») ; fin de ligne par retour chariot ;
- texte en Latin-1 / Windows-1252 (cas courant), en UTF-8 ou dans le jeu DOS / Atari (é = 0x82, fichiers faits sous
  DOS) : reconnu tout seul.

Le plein écran occupe tout le bureau (la barre de menus reste visible) et marche dans toutes les résolutions,
couleur ou monochrome. En couleur, le plein écran règle ses propres couleurs (sauf le blanc et le noir de la
barre de menus) et remet la palette d'origine en sortant, ou dès qu'une autre fenêtre passe devant.
En 4 couleurs (moyenne résolution), le fond est bleu nuit uni. Les textes utilisent une police dessinée pour l'occasion (tirée de DejaVu Sans), en deux tailles
selon la hauteur de l'écran.

Le micro de la liste vient d'une lecture rapide du début de chaque piste, en tâche de fond. Un fichier dont les
paroles commencent tard peut n'être reconnu qu'au moment où il est joué.

Matériel utilisé selon la machine :

- STE, Mega STE (et Mega ST) : le glissement des lignes passe par le blitter, par tranches d'environ 1 ms pour
  laisser passer les interruptions MIDI (environ 20 % plus rapide que le processeur, mesuré sous émulateur) ;
  le blitter est aussi activé pour le VDI pendant le plein écran, puis remis comme avant ;
- Falcon : le blitter n'y apporte rien (mesuré sous émulateur), le 68030 fait la copie ;
- TT (pas de blitter) : les images des lignes de texte et du fond sont en TT-RAM, plus rapide pour le 68030 ;
- ST sans blitter : copie par le processeur (instructions de copie en bloc du 68000).

Sous émulateur, le glissement d'une ligne prend environ une demi-seconde en une douzaine d'étapes sur ST 8 MHz,
avec une copie de l'écran d'environ 8 ms (STE, blitter), 11 ms (ST) ou 13 ms (TT en 640 x 480).
Pas encore mesuré sur de vraies machines.

## Fenêtre des instruments

Le bouton à petites barres (ou la touche **V**) ouvre une fenêtre avec une ligne par canal MIDI :
- numéro du canal ;
- barre de niveau : force des notes jouées, avec une retombée lente ;
- nom de l'instrument : noms General MIDI (dans la langue choisie, en anglais s'ils n'y sont pas traduits), ou noms du MT-32 quand le MT-32 joue
  un fichier prévu pour lui ou sans traduction (avec la traduction, ce sont les instruments d'origine du fichier).
  Canal 10 : le nom de la batterie.

Elle s'ouvre collée à droite de la fenêtre principale et la suit quand on la déplace (aimant). Pour la détacher,
il suffit de l'éloigner. En couleur, les barres sont vertes ; en monochrome, noires. Elle fonctionne sur toutes les machines,
STF compris.

Un **clic dans la fenêtre** (ou la touche **M**) passe à la vue suivante : instruments → notes → portées → instruments.
Le choix est mémorisé.

Dans les vues notes et portées, la ligne du haut indique ce qui est affiché : **Tous les canaux**, ou un canal avec
son instrument (par exemple « 1 Piano à queue »), mis à jour quand l'instrument change. Un clic sur le **<** à gauche
de cette ligne passe au canal précédent, un clic ailleurs sur la ligne au canal suivant (touche **C** : suivant).
Seuls les canaux utilisés par le morceau sont proposés. Avec un seul canal, la plage de hauteurs s'adapte à ce canal :
les notes sont plus grandes et la portée lisible. Le choix est mémorisé.

## Notes et portées

- **Notes** (vue « piano roll », comme dans un séquenceur) : une ligne par hauteur de note, la longueur du trait suit la durée.
  Les lignes pointillées horizontales marquent les do, les verticales les temps et les mesures (d'après la signature
  du fichier). En bas, une bande montre les coups de batterie. La plage de hauteurs s'adapte au morceau.
- **Portées** : les notes sur une portée en clé de sol et une en clé de fa, avec dièses et lignes supplémentaires,
  et un trait qui montre la durée. Il n'y a pas de signes de rythme (croches, silences) : un fichier MIDI ne dit pas
  comment l'écrire, et le deviner donnerait souvent une partition illisible.

L'image ne défile pas : une ligne verticale, le « maintenant », la balaie de gauche à droite puis repart à gauche,
comme sur un oscilloscope. À sa droite, les notes à venir (environ les deux tiers de la fenêtre), puis un blanc ;
à sa gauche, les notes qui viennent d'être jouées. Ce balayage ne redessine que quelques colonnes à chaque image :
un vrai défilement de toute la fenêtre serait trop lourd pour un ST à 8 MHz.

En couleur, chaque canal a sa couleur (5 couleurs en 16 couleurs et plus, 3 en moyenne résolution), et le numéro de canal
de la vue instruments prend la même couleur. En monochrome, tout est en noir. En mode 16 bits du Falcon (True Color),
les notes s'affichent en noir et blanc.

Charge mesurée sous émulateur avec un fichier General MIDI chargé (12 canaux), en plus de la lecture elle-même :
environ 20 à 25 % sur ST 8 MHz (2 à 3 images par seconde), 13 % sur Falcon, 4 % sur TT (10 images par seconde).
La vue instruments reste la plus légère. Quand la fenêtre est entièrement visible ou partiellement recouverte, l'image
est écrite directement dans la mémoire de l'écran (ST, STE, TT, Falcon en 2 à 256 couleurs ou monochrome) ; avec une
carte graphique ou si cela pose problème, la ligne `NOTEFAST=0` dans la section de la machine, dans `AMPLAY.INF`,
fait tout passer par le VDI (plus lent).

## Clavier

| Touche | Action |
|---|---|
| Espace | Lecture / pause |
| S | Stop |
| N ou flèche droite | Morceau suivant |
| P ou flèche gauche | Morceau précédent (ou début du morceau après 3 s) |
| Flèches haut / bas | Déplacer la sélection |
| Return / Enter | Jouer le morceau sélectionné |
| Delete | Retirer le morceau sélectionné |
| + / - | Volume |
| A | Aléatoire |
| R | Répétition |
| Y | Synthé suivant |
| T | Traduction GM → MT-32 oui / non (synthé MT-32) |
| V | Fenêtre des instruments (en karaoké : vumètre sous les paroles) |
| K | Karaoké plein écran |
| M | Vue suivante : instruments, notes, portées |
| C | Canal suivant dans les vues notes et portées |
| F / D | Ajouter un fichier / un dossier |
| O / E | Ouvrir / enregistrer une liste |
| L | Langue suivante |
| Help | À propos |
| Q | Quitter (programme) ou fermer la fenêtre (accessoire) |

## Langues

Tous les textes de l'interface sont dans des fichiers texte, un par langue, dans le dossier `AMPLANG` à côté du programme
(à la racine du disque de démarrage pour l'accessoire). Le nom du fichier est le code affiché sur le bouton :
`EN.TXT` (anglais, langue de référence), `FR.TXT`, `ES.TXT`, `DE.TXT`, `IT.TXT`, `PT.TXT` (portugais du Brésil),
`NL.TXT`, `SV.TXT`, `DA.TXT`, `ID.TXT` (indonésien).

- Au premier lancement, l'interface prend la langue du TOS (cookie `_AKP`, sinon pays du TOS) : allemand, français,
  espagnol, italien, suédois, danois ou néerlandais ; anglais pour les autres. La dernière langue choisie est ensuite
  gardée dans `AMPLAY.INF` (`LANG=`).
- Une ligne par texte : `CLÉ=texte`. Les lignes qui commencent par `#` sont des commentaires ; un texte entre
  guillemets garde ses espaces au début et à la fin.
- Codage reconnu tout seul : UTF-8, Latin-1 ou jeu de caractères Atari. Les polices de l'Atari n'ont que l'alphabet
  latin (avec accents), le grec et l'hébreu : pas de chinois, de russe, d'arabe ni de japonais.
- Un texte absent d'un fichier est pris dans `EN.TXT`. Les noms des 128 instruments General MIDI et des batteries
  sont traduits dans les 10 langues.
- Pour ajouter une langue : copier `EN.TXT` sous le code de la langue (par exemple `PL.TXT`) et traduire les textes.
  Garder les `%s`, `%d`, `%u`, `%ld`, `%.30s` et les `[ ] |` des boîtes d'alerte (30 caractères au plus par ligne,
  10 par bouton) : un texte qui ne les respecte pas est ignoré et remplacé par l'anglais.
- Les traductions autres que le français et l'anglais n'ont pas encore été relues par des locuteurs.
- Les noms des sons du MT-32 restent ceux de Roland (non traduits), comme les noms des synthés et des machines.

## Fichiers lus

- Fichiers MIDI standard `.MID` (et `.SMF`), formats 0, 1 et 2, sans limite de nombre de pistes ;
- `.RMI` (fichiers MIDI de Windows), `.KAR` (karaoké, paroles affichées et plein écran) ;
- paroles des fichiers MIDI (méta-événement « Lyric ») : ligne 2 et plein écran ;
- temps en noires ou en SMPTE ;
- fichiers abîmés (tronqués, longueurs fausses) : joués jusqu'à l'endroit lisible.

Taille : limitée par la mémoire libre pour le programme. L'accessoire réserve 160 Ko au démarrage
(un accessoire ne peut plus réserver de mémoire ensuite). Pour changer cette taille : ligne `ACCMEM=` (en Ko)
dans la section de la machine, dans `AMPLAY.INF`, puis redémarrer.

## Limites

- Le port MIDI transmet 3 125 octets par seconde : un fichier très chargé peut prendre du retard.
- La lecture utilise le Timer A du MFP. Si un autre programme l'utilise déjà, la lecture est refusée avec un message.
- Charge du processeur (mesurée sous émulateur) : sur ST 8 MHz, environ 3 % pour un fichier léger
  et jusqu'à environ 20 % pour un fichier General MIDI chargé ; deux fois moins sur Mega STE 16 MHz.
- Accessoire : par précaution, arrêter la lecture avant de changer de résolution (le système recharge les accessoires).
- Le bouton **?** indique comment partent les octets MIDI : « interruption » (normal) ou « scrutation (lent) »,
  mode de secours si le système ne laisse pas passer l'interruption d'émission (environ 1 000 octets par seconde).

## Compilation

Chaîne [`m68k-atari-mint-gcc`](http://vincent.riviere.free.fr/soft/m68k-atari-mint/) (Vincent Rivière, page en anglais) et [gemlib](https://github.com/freemint/gemlib) : `make` à la racine du dépôt.

## Crédits

- Interface reprise de CEMPLAY (CosmosEx Media Player, Atarinside.com).
- [mt32-pi](https://github.com/dwhinham/mt32-pi) de Dale Whinham : commandes de bascule MT-32 / SoundFont.
- Noms des timbres du MT-32 : [documentation de Polyphone, « Les standards MIDI »](https://www.polyphone.io/fr/documentation/manual/annexes/midi-standards).
- Table de correspondance des instruments General MIDI → MT-32 : [ScummVM](https://www.scummvm.org/) (fichier `audio/mididrv.cpp`, version 2.0, GPL v2 ou ultérieure).
- Batterie du MT-32 (pour la traduction GM → MT-32) : manuel du MT-32 (Roland) et tableau comparatif GM / MT-32 de Battle of the Bits, [« Specification of General MIDI and Roland MT-32 patches »](https://battleofthebits.com/lyceum/View/Specification+of+General+MIDI+and+Roland+MT-32+patches) (page en anglais).
- Polices du karaoké plein écran : tirées de DejaVu Sans Bold (licence Bitstream Vera, voir `LICENSE-DEJAVU.txt`).
- Reprogrammation du MT-32 en General MIDI : fichier `MTGM.MID` de Roland Corp U.S. (« MT-32 to General MIDI », 1993), non fourni, à télécharger chez Roland (lien plus haut).
