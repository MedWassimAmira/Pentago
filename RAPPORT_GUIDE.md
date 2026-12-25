# Guide du rapport

Ce guide associe chaque partie du rapport à une capture de code et à une capture d'écran. Les images du jeu sont prêtes dans `captures/` ; pour en refaire une, appuyez sur `F12` dans le jeu.

**Conseils pour les captures de code** : police à chasse fixe de 13 à 14 points, 100 colonnes visibles, 25 à 45 lignes par image. Cherchez les fonctions par leur nom, les numéros de ligne pouvant changer.

## Plan proposé

| Partie | Pages | Contenu |
|---|---|---|
| 1. Introduction | 1 | le jeu, la question posée, les objectifs |
| 2. Règles et modélisation | 2 | règles exactes, cas limites, bitboards |
| 3. Architecture | 1 | séparation moteur / interface |
| 4. MCTS | 3 | quatre phases, UCB1, choix d'ingénierie |
| 5. Alpha-Bêta | 2 à 3 | élagage, table de transposition, heuristique |
| 6. Interface | 2 | parcours, thèmes, Vision IA |
| 7. Tests et mesures | 2 | tests unitaires, protocole, résultats |
| 8. Conclusion | 1 | bilan, limites, perspectives |

## Quoi capturer, et quoi en dire

### 2. Règles et modélisation

| Fichier | Fonction | Idée à expliquer |
|---|---|---|
| `types.h` | `Board`, `Move` | un plateau = deux entiers de 64 bits, un coup = 4 octets |
| `bitboard.h` | `five_in_direction`, `has_five` | cinq bits consécutifs détectés sans boucle |
| `bitboard.h` | `quad_extract`, `quad_rotate` | 9 bits extraits, une lecture de table, 9 bits replacés |
| `rules.c` | `rules_result`, `rules_is_legal` | double alignement = nul, rotation omise si victoire à la pose |
| `rules.c` | `rules_find_win` | problème renversé : 9 tests au lieu de 288 coups joués |

Les masques, à présenter en tableau :

| Direction | Décalage | Masque | Cases de départ | Lignes |
|---|---|---|---|---|
| Horizontale | 1 | `0x0C30C30C3` | colonnes A et B | 12 |
| Verticale | 6 | `0xFFF` | lignes 1 et 2 | 12 |
| Diagonale `\` | 7 | `0xC3` | A1, B1, A2, B2 | 4 |
| Diagonale `/` | 5 | `0xC30` | E1, F1, E2, F2 | 4 |

Total : 32 lignes gagnantes. Le masque empêche une ligne de déborder sur la rangée suivante.

### 3. Architecture

Reprendre le schéma de la diapositive 4. À montrer : `make cli` compile sans Raylib.

### 4. MCTS

| Fichier | Fonction | Idée à expliquer |
|---|---|---|
| `ai_mcts.c` | `ucb1`, `select_child` | exploitation + exploration, élargissement progressif |
| `ai_mcts.c` | `expand` | arène de nœuds : aucun `malloc` pendant la recherche |
| `ai_mcts.c` | `playout` | simulation qui joue toujours une victoire immédiate |
| `ai_mcts.c` | `backpropagate` | `value = 1 - value` à chaque étage |
| `ai_mcts.c` | `proof_from_children` | une victoire ou une défaite certaine remonte dans l'arbre |

Formule, avec *w* les gains de l'enfant, *n* ses visites et *N* celles du parent :

$$\text{UCB1} = \frac{w}{n} + c\sqrt{\frac{\ln N}{n}}$$

À discuter : `c` vaut 1,2 pour le Stratège, dont les simulations valent 0, ½ ou 1. Le Grand Maître utilise 0,25, car il mélange à parts égales le résultat d'une simulation et l'avis de l'heuristique, un signal bien moins bruité.

### 5. Alpha-Bêta

| Fichier | Fonction | Idée à expliquer |
|---|---|---|
| `ai_alphabeta.c` | `negamax` | un seul code pour les deux joueurs, la coupe `alpha >= beta` |
| `ai_alphabeta.h` | `AbFrame` | l'état de chaque étage est conservé : recherche suspendable |
| `ai_alphabeta.c` | `leaf_value` | fin de partie, victoire en un coup, table de transposition |
| `ai_alphabeta.c` | `evaluate_board` | lignes ouvertes et centres de quadrants |
| `zobrist.c` | `zobrist_init`, `tt_store` | une empreinte par motif de quadrant |

Heuristique, du point de vue du joueur au trait :

| Élément | Poids |
|---|---|
| Victoire | 1 000 000 moins la distance en demi-coups |
| Ligne ouverte de 4 / 3 / 2 / 1 billes | 120 / 30 / 6 / 1 |
| Centre de quadrant | 8 |

### 6. Interface

| Image | Légende suggérée |
|---|---|
| `captures/01_accueil.png` | Accueil : couleur, niveau et modes de jeu |
| `captures/02_phase2_pivoter.png` | Phase 2 : flèches et aperçu incliné du quadrant |
| `captures/03_vision_ia.png` | Vision IA : chances de victoire de chaque case |
| `captures/04_victoire.png` | Victoire et bilan de la partie |
| `captures/05_revue.png` | Revue : courbe et plus grosse erreur |
| `captures/06_defi.png` | Défi tactique à solution unique |
| `captures/07_arene.png` | Arène : MCTS contre Alpha-Bêta |
| `captures/08_theme_bois.png` | Thème Bois Scandinave |

Code à montrer : `ui.c`, fonction `update_game` (l'IA avance de 11 ms par image) et `ui_board.c`, fonction `quad_pose` (animation de rotation).

### 7. Tests et mesures

Capturer la sortie de `./pentago --test`. Principe à expliquer : chaque routine rapide est comparée à une version naïve sur des positions aléatoires. C'est ainsi qu'un vrai défaut de déduplication a été trouvé : un coup gagnant à la pose pouvait donner la même position qu'un coup avec rotation.

**Protocole du tournoi**

1. Fermer les autres applications, brancher l'ordinateur sur secteur.
2. Lancer `./pentago --bench 50 200`. Compter jusqu'à une dizaine de minutes.
3. Recopier le bilan affiché et garder `benchmark_pentago.csv`.
4. Charger ce fichier dans la diapositive 9 de `presentation.html`.

Équité : même temps par coup, et chaque ouverture de deux coups aléatoires est jouée deux fois, couleurs inversées.

**Résultats** *[À remplacer par vos résultats de benchmark]*

| | MCTS | Alpha-Bêta |
|---|---|---|
| Victoires | *[à compléter]* | *[à compléter]* |
| Temps moyen par coup | *[à compléter]* | *[à compléter]* |
| Simulations ou nœuds par seconde | *[à compléter]* | *[à compléter]* |
| Profondeur moyenne | *[à compléter]* | *[à compléter]* |

Nuls : *[à compléter]*. Processeur utilisé : *[à compléter]*.

Points de vigilance :

- Donner l'intervalle de confiance affiché par le programme. S'il contient 50 %, les données ne permettent pas de désigner un meilleur moteur.
- Une simulation MCTS joue une partie entière, un nœud Alpha-Bêta est une seule position : ne pas comparer ces deux débits entre eux.

Colonnes du CSV : `a_` désigne MCTS, `b_` désigne Alpha-Bêta. Graphiques utiles : répartition des issues, durée des parties en demi-coups, résultats selon la couleur jouée.

### 8. Limites et perspectives

- La recherche tourne sur un seul cœur, par choix de portabilité.
- Quand l'arène de nœuds est pleine, la recherche continue sans agrandir l'arbre.
- Les poids de l'heuristique sont réglés à la main ; un apprentissage par renforcement (TD-learning) pourrait les ajuster.

## Avant de rendre

- [ ] `make test` affiche 0 échec
- [ ] Tableau de résultats rempli avec vos propres mesures
- [ ] CSV chargé dans la diapositive 9, puis export PDF
- [ ] Noms, encadrante et date vérifiés
