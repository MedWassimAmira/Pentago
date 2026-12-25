# PENTAGO AI

Moteur d'intelligence artificielle et interface graphique pour le Pentago, en C11.

Fait par **Med Wassim Amira & Mohamed Kallel**, encadrés par **Imen Ben Mansour**

![Vision IA](captures/03_vision_ia.png)

## Démarrage rapide

La version console ne demande qu'un compilateur C :

```sh
make test              # tests unitaires
make bench N=20 MS=200 # 20 parties MCTS contre Alpha-Bêta, 200 ms par coup
```

L'interface graphique a besoin de **Raylib 5.5**. Le plus simple est CMake, qui la télécharge tout seul si elle manque :

```sh
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
./build/pentago
```

### Avec make

| Système | Installer Raylib | Compiler |
|---|---|---|
| Windows (MSYS2, terminal **UCRT64** ou **MINGW64**) | `pacman -S make $MINGW_PACKAGE_PREFIX-gcc $MINGW_PACKAGE_PREFIX-raylib` | `make` |
| macOS | `brew install raylib` | `make` |
| Arch Linux | `sudo pacman -S raylib` | `make` |
| Ubuntu, Debian | voir ci-dessous | `make RAYLIB_PATH=...` |

Compiler Raylib sur Ubuntu ou Debian :

```sh
sudo apt install build-essential git libgl1-mesa-dev libx11-dev libxrandr-dev \
                 libxinerama-dev libxcursor-dev libxi-dev libasound2-dev
git clone --depth 1 --branch 5.5 https://github.com/raysan5/raylib.git ../raylib
make -C ../raylib/src PLATFORM=PLATFORM_DESKTOP
make RAYLIB_PATH=../raylib/src
```

Le code utilise des fonctions intégrées de GCC et Clang : Visual C++ n'est pas pris en charge.

## Commandes

| Commande | Effet |
|---|---|
| `./pentago` | interface graphique |
| `./pentago --test` | tests unitaires |
| `./pentago --bench 50` | 50 parties IA contre IA, écrit `benchmark_pentago.csv` |
| `./pentago --bench 50 400` | idem avec 400 ms par coup |

`pentago_cli` accepte les mêmes options, sans Raylib. Sous Windows, ajoutez `.exe`.

## Contrôles

**Souris** : cliquez sur une case pour poser, puis sur une flèche pour tourner. On peut aussi cliquer sur la moitié gauche (antihoraire) ou droite (horaire) d'un quadrant. Un clic droit reprend la bille tant que la rotation n'est pas jouée.

| Touche | Action | Touche | Action |
|---|---|---|---|
| `1` à `4` | tourner Q0 à Q3 (horaire) | `V` | Vision IA |
| `Maj` + `1` à `4` | idem, antihoraire | `H` | indice |
| `←` `→` | naviguer dans la revue | `U` | annuler |
| `Échap` | retour | `N` | nouvelle partie |
| `F11` | plein écran | `T` / `S` | thème / son |
| `F12` | capture d'écran PNG | | |

## Règles

1. Poser une bille de sa couleur sur une case vide.
2. Tourner un des quatre quadrants de 90°.
3. Le premier à aligner cinq billes gagne.

Cinq billes dès la pose : victoire immédiate, sans rotation. Alignement des deux couleurs après une rotation : match nul. Plateau plein sans alignement : match nul.

## Niveaux

| Niveau | Moteur | Réflexion |
|---|---|---|
| Novice | hasard, mais gagne ou pare une menace immédiate | instantanée |
| Tactique | Alpha-Bêta, profondeur 2 | quelques ms |
| Stratège | MCTS, simulations intelligentes, c = 1,2 | 400 ms |
| Grand Maître | MCTS guidé par l'heuristique, c = 0,25 | 1 500 ms |

## Organisation du code

| Fichier (`src/`) | Rôle |
|---|---|
| `types.h` | structures partagées |
| `bitboard` | alignements et rotations en temps constant |
| `rules` | légalité, coups sans doublons, victoire en un coup, historique |
| `zobrist` | générateurs aléatoires, empreintes, table de transposition |
| `ai_alphabeta` | Negamax, Alpha-Bêta suspendable, heuristique |
| `ai_mcts` | MCTS, UCB1, arène de nœuds, carte de chaleur |
| `agent` | les quatre niveaux derrière une interface unique, indices |
| `benchmark` | arène IA contre IA, CSV |
| `puzzles` | cinq défis à solution unique |
| `tests` | suite de tests unitaires |
| `timing` | horloge portable |
| `ui`, `ui_draw`, `ui_board`, `ui_panel`, `ui_audio` | interface Raylib |
| `theme.h` | palettes et dimensions |
| `font_data.h` | police Barlow embarquée (licence OFL, voir `licences/`) |

Les fichiers du moteur n'incluent jamais Raylib.

## Documents

- `presentation.html` : 14 diapositives, à ouvrir dans un navigateur. `←` `→` pour naviguer, `F` plein écran, `N` notes de l'orateur, `Ctrl+P` pour un PDF.
- `RAPPORT_GUIDE.md` : plan du rapport et captures à placer.
- `captures/` : captures d'écran du jeu.
