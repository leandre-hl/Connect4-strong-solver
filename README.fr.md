[🇫🇷 Français](README.fr.md) | [🇬🇧 English](README.md)

# Puissance 4 — Solveur fort

Un solveur de Puissance 4 écrit en C. Il calcule le score exact de n'importe quelle position du plateau 7 × 6 et joue parfaitement. Il suit le tutoriel de Pascal Pons, [Solving Connect 4: How to Build a Perfect AI](http://blog.gamesolver.org/solving-connect-four/), avec quelques améliorations : multithreading, coupures anticipées par la table de transposition et bibliothèque d'ouvertures.

## Score d'une position

Le score est donné du point de vue du joueur au trait, en supposant que les deux joueurs jouent parfaitement :

- positif s'il gagne : 22 moins le nombre de pions qu'il a joués au moment de gagner (plus la victoire est rapide, plus le score est élevé) ;
- 0 pour un match nul ;
- négatif s'il perd : le nombre de pions joués par le gagnant, moins 22.

Le mode faible (`weak`) ne donne que le résultat (−1, 0 ou +1). Il est beaucoup plus rapide.

## Techniques utilisées

| Technique | Où | Pourquoi |
|---|---|---|
| Bitboards de 64 bits (un bit sentinelle par colonne) | [game.h](include/game.h) | coups, détection des alignements et clés en quelques opérations sur des entiers |
| Negamax avec élagage alpha-bêta | [solver.c](src/solver.c) | coupe les branches qui ne peuvent pas changer le résultat |
| Recherches à fenêtre nulle successives | [solver.h](include/solver.h) | chaque recherche répond à « score > t ? » et coupe beaucoup plus qu'une fenêtre large |
| Ordre des coups : nombre de menaces créées, puis colonnes centrales | [move_ordering.c](src/move_ordering.c) | le premier coup essayé est presque toujours le meilleur |
| Suppression des coups directement perdants | [game.h](include/game.h) | élimine les coups qui laissent l'adversaire gagner au coup suivant |
| Table de transposition sans verrou, bornes inférieures et supérieures | [transposition_table.h](include/transposition_table.h) | une même position est atteinte par de nombreux ordres de coups |
| Clé canonique (une position et son miroir partagent leur entrée) | [game.h](include/game.h) | moitié moins de positions à résoudre |
| Coupures anticipées par la table (*Enhanced Transposition Cutoffs*) | [solver.c](src/solver.c) | un fils déjà connu peut couper le nœud sans aucune recherche |
| Multithreading : ABDADA et *Young Brothers Wait* | [parallel_solver.h](include/parallel_solver.h) | les threads se répartissent l'arbre d'une même recherche |
| Bibliothèque d'ouvertures | [opening_book.h](include/opening_book.h) | les premiers coups, les plus coûteux, sont lus au lieu d'être calculés |

## Compilation

Le projet utilise GCC et Make. `make help` liste toutes les cibles et leurs variables.

```bash
make            # jeu (connect4) et solveur (c4solver), optimisés, dans build/release/
make debug      # les deux dans build/debug/, avec -O0 et les sanitizers address/undefined
make clean      # supprime build/
```

## Jouer contre le solveur

```bash
make run-ai                         # vous êtes JAUNE et jouez en premier
make run-ai ARGS="--second"         # le solveur joue en premier, vous êtes ROUGE
make run-ai ARGS="--exact"          # affiche le score exact de chaque coup (plus lent mais toujours fluide)
make run-ai ARGS="-w"               # solveur faible : victoire, nul ou défaite seulement
make run-ai ARGS="--no-book"        # sans la bibliothèque d'ouvertures
make run-ai ARGS="-j 8"             # 8 threads (par défaut : autant que de cœurs)
make run                            # deux joueurs humains
```

Les options se combinent, par exemple `ARGS="--second -w -j 4"`. Par défaut, le solveur utilise autant de threads que la machine a de cœurs.

Avec `-w`, le solveur ne calcule que le résultat de chaque coup (+1 gagne, 0 nul, −1 perd), ce qui est beaucoup plus rapide. Il joue toujours un coup gagnant s'il en existe un, mais il ne distingue plus une victoire rapide d'une victoire lente : il ne cherche donc plus à gagner le plus vite possible, ni à retarder sa défaite.

À votre tour, entrez un numéro de colonne (`0` à `6`). Le solveur affiche son évaluation de chaque colonne : un score positif signifie que le joueur au trait gagne, un score négatif qu'il perd. Contre le solveur, vous pouvez aussi taper `s` : le solveur affiche alors cette même évaluation pour vos propres coups, puis vous choisissez.

Par défaut, seul le coup choisi est résolu exactement. Le solveur résout d'abord une colonne centrale. Il teste ensuite chaque autre coup par une seule recherche à fenêtre nulle (« bat-il le meilleur score trouvé ? ») et ne le résout exactement que si c'est le cas. Un coup qui ne bat pas le meilleur score est affiché avec un majorant, par exemple `≤ -2`. C'est 1,5 à 10 fois plus rapide, et le coup joué est le même. Avec `--exact`, tous les scores sont exacts.

Sans bibliothèque d'ouvertures (fichier absent, ou `--no-book`), les premiers coups peuvent prendre de quelques secondes à plusieurs minutes. Avec la bibliothèque, ils sont instantanés (voir plus bas).

## Solveur en ligne de commande

`build/release/c4solver` lit une position par ligne sur l'entrée standard. Une position est la suite des colonnes jouées, numérotées à partir de 1 (par exemple `4453`). Pour chaque position, il écrit :

```text
<position> <score> <noeuds_explores> <temps_en_microsecondes>
```

```bash
build/release/c4solver < positions.txt              # séquentiel
build/release/c4solver -j 8 < positions.txt         # 8 threads
build/release/c4solver -w < positions.txt           # mode faible : victoire, nul ou défaite
build/release/c4solver --no-book < positions.txt    # sans la bibliothèque d'ouvertures
```

Avec plusieurs threads, le résultat est identique à celui du solveur séquentiel. Les threads sont créés une seule fois, et ne sont réveillés que si une position demande plus d'un millier de nœuds. Les positions faciles ne coûtent donc pas plus cher qu'en séquentiel.

## Bibliothèque d'ouvertures

La bibliothèque contient le score exact de toutes les positions non terminales jusqu'à `D` pions. Une position et son symétrique n'y figurent qu'une fois. Elle est enregistrée dans `opening_book.bin`, un fichier ignoré par git.

```bash
make book                    # profondeur 7, autant de threads que de cœurs
make book DEPTH=6 THREADS=8  # autre profondeur, 8 threads
```

**Utilisation.** Si `opening_book.bin` existe dans le dossier courant, `c4solver` et `connect4 --ai` le chargent au démarrage. Les positions qu'il contient obtiennent alors leur score sans recherche, que ce soit à la racine ou au milieu d'une recherche. `c4solver --no-book` l'ignore.

**Profondeur.** Le temps de résolution chute nettement entre 6 et 7 pions : au-delà de 7 pions, une position se résout en environ 0,1 s. Avec `D = 7`, le premier coup que l'IA doit vraiment calculer ne prend donc qu'une fraction de seconde. La bibliothèque contient alors 38 203 positions et occupe 299 Ko. Chaque profondeur supplémentaire multiplie la taille par 3 environ, pour un gain à peine perceptible.

**Génération**, en trois étapes :

1. **Énumération** des positions de profondeur `D`, sans les positions déjà gagnées.
2. **Résolution.** Chaque thread fait tourner un solveur séquentiel sur ses propres positions, et tous partagent **une seule table de transposition**. Avec des milliers de petites recherches, ce parallélisme est presque parfait. Le solveur parallèle, lui, partage chaque recherche entre les threads, ce qui fait perdre l'essentiel de leur temps. Sur 18 threads, la génération est environ 18 fois plus rapide. Deux détails complètent ce schéma :
   - les positions sont traitées dans l'ordre d'un parcours en profondeur : des positions voisines sont résolues en même temps et partagent leurs sous-arbres dans la table ;
   - la première sonde est centrée sur le score de la position précédente, souvent identique, ce qui réduit le nombre de sondes de 4 à 6 à seulement 2.
3. **Déduction** des profondeurs inférieures par negamax, sans aucune recherche.

Le fichier n'est écrit qu'une fois tout calculé (dans un `.tmp`, puis renommé). Une génération interrompue ne laisse donc pas de fichier incomplet, mais elle repart de zéro. Chaque position occupe 8 octets : la clé de 49 bits suivie du score sur 7 bits, dans un tableau trié lu par dichotomie.

## Benchmark

Le benchmark suit le [protocole de test de Pascal Pons](http://blog.gamesolver.org/solving-connect-four/02-test-protocol/). Chaque jeu de test contient 1 000 positions et leurs scores attendus.

**Les jeux de test ne sont pas inclus dans le dépôt.** `make data` les télécharge dans `bench/data/`. On peut aussi les récupérer à la main depuis la [page du protocole de test](http://blog.gamesolver.org/solving-connect-four/02-test-protocol/), qui donne un lien vers chacun (par exemple `http://blog.gamesolver.org/data/Test_L3_R1`). Le lanceur compare le score calculé au score attendu : il doit être identique en mode fort, et seul son signe est vérifié en mode faible.

**La bibliothèque d'ouvertures est ignorée par défaut** : les temps mesurent ainsi la recherche elle-même, et restent comparables d'une version à l'autre.

```bash
make data                                  # télécharge les six jeux de test dans bench/data/
make bench                                 # lance tous les jeux de test
make bench SET=Begin-Hard LIMIT=100        # 100 premières positions d'un seul jeu
make bench THREADS=8                       # solveur multithread
make bench WEAK=1                          # mode faible
make bench USE_BOOK=1                      # avec la bibliothèque d'ouvertures
make bench STEP=16 LABEL="commentaire"     # étape du tutoriel et commentaire libre, écrits dans le CSV
make bench RESULTS=bench/autre.csv         # autre fichier récapitulatif
make bench PERPOS=bench/par_position.csv   # enregistre aussi le résultat de chaque position
```

| `SET` | Fichier | Positions |
|---|---|---|
| `End-Easy` | `Test_L3_R1` | fin de partie |
| `Middle-Easy` | `Test_L2_R1` | milieu de partie, fin proche |
| `Middle-Medium` | `Test_L2_R2` | milieu de partie |
| `Begin-Easy` | `Test_L1_R1` | début de partie, fin proche |
| `Begin-Medium` | `Test_L1_R2` | début de partie |
| `Begin-Hard` | `Test_L1_R3` | début de partie, fin lointaine |

`LIMIT` s'applique à chaque jeu de test sélectionné. Le tableau affiché donne, pour chaque jeu :
- le nombre de positions traitées ;
- le nombre d'erreurs ;
- le temps moyen par position ;
- le nombre moyen de nœuds explorés ;
- le débit, en milliers de nœuds par seconde.

Le programme renvoie un code de sortie non nul si un score est faux ou si la sortie est incomplète.

Chaque exécution ajoute une ligne par jeu de test dans `bench/results.csv`. Les champs sont séparés par `;`, ce qui permet d'ouvrir le fichier directement dans Excel ou LibreOffice. Le script peut aussi être lancé sans Make : `bench/bench.sh -h` liste ses options.

## Structure du projet

```text
├── Makefile                 compilation, jeu, benchmark, bibliothèque d'ouvertures (make help)
├── bench/
│   ├── bench.sh             lance les jeux de test, vérifie les scores, écrit les CSV
│   ├── plot_progress.py     trace le graphique d'évolution des performances (make plot)
│   ├── progress.{fr,en}.svg graphique d'évolution des performances
│   └── data/                jeux de test, non inclus (make data)
├── include/                 un en-tête par module, documentant son interface
└── src/
    ├── game.c               position <-> clé ou suite de coups (les bitboards sont dans game.h)
    ├── move_ordering.c      ordre des coups
    ├── transposition_table.c
    ├── solver.c             recherche alpha-bêta
    ├── parallel_solver.c    solveur multithread
    ├── opening_book.c       génération, sauvegarde et lecture de la bibliothèque d'ouvertures
    ├── ai_player.c          choix du coup de l'IA
    ├── user_interface.c     affichage du plateau et saisie des coups
    ├── main_play.c          programme connect4 (jeu)
    └── main_solver.c        programme c4solver (protocole du benchmark)
```

## Feuille de route

1. ~~Negamax et bitboards~~
2. ~~Élagage alpha-bêta~~
3. ~~Ordre des coups simple~~
4. ~~Table de transposition (bornes supérieures)~~
5. ~~Recherche à fenêtre nulle~~
6. ~~Éviter les coups directement perdants~~
7. ~~Meilleur ordre des coups~~
8. ~~Tables de transposition améliorées~~
9. ~~Table de transposition avec bornes inférieures~~
10. ~~Multithreading~~
11. ~~Positions symétriques~~ (abandonné car sans gain)
12. ~~Meilleur parallélisme (Young Brothers Wait)~~
13. ~~Heuristiques de menaces (menaces paires/impaires)~~
14. ~~Meilleure implémentation du meilleur coup de l'IA, sans évaluer tous les coups~~
15. ~~Optimisations bas niveau~~
16. ~~N'explorer que la moitié des coups quand la position est symétrique~~
17. ~~Ordre des coups selon la parité des menaces~~ (abandonné car sans gain)
18. ~~Bibliothèque d'ouvertures~~

## Évolution des performances

![Temps moyen de résolution d'une position à chaque étape, pour chaque jeu de test](bench/progress.fr.svg)

Chaque point est le temps moyen par position de la dernière mesure complète d'une étape, en mode fort, tel qu'enregistré dans `bench/results.csv`. Un jeu de test n'apparaît qu'à partir de l'étape où il devenait possible de le résoudre en un temps raisonnable. Sur Middle-Easy, le temps par position est passé de 1,2 s avec l'alpha-bêta seul à environ 0,1 ms, soit un gain d'environ 10 000.

À lire avec trois précautions :

- les numéros sont ceux des étapes enregistrées dans le CSV, qui ne suivent pas exactement la feuille de route ;
- Begin-Hard n'a été mesuré que sur ses 100 premières positions ;
- le CSV n'enregistre pas le nombre de threads. Le bond des étapes 10 à 12 sur les jeux faciles vient probablement de mesures multithreads, où démarrer les threads coûte plus cher que de résoudre la position.

Le graphique se régénère avec `make plot` après de nouvelles mesures.

<details>
<summary>Valeurs du graphique (temps moyen par position)</summary>

| Étape | End-Easy | Middle-Easy | Middle-Medium | Begin-Easy | Begin-Medium | Begin-Hard |
|---|---:|---:|---:|---:|---:|---:|
| 1. Negamax + bitboards | 248 µs | – | – | – | – | – |
| 2. Alpha-bêta | 18,7 µs | 1,2 s | – | – | – | – |
| 3. Ordre des coups | 11,7 µs | 65,2 ms | 1,14 s | – | – | – |
| 4. Table de transposition | 26,3 µs | 6,02 ms | 63,2 ms | – | – | – |
| 5. Fenêtre nulle | 24,7 µs | 575 µs | 56,4 ms | 13,5 ms | – | – |
| 6. Coups perdants évités | 20,6 µs | 363 µs | 35,2 ms | 4,67 ms | – | – |
| 7. Meilleur ordre des coups | 20,5 µs | 94,9 µs | 3,7 ms | 326 µs | 92,7 ms | – |
| 8. Tables améliorées | 8,49 µs | 75,1 µs | 7,27 ms | 618 µs | 246 ms | – |
| 9. Bornes inférieures | 9,64 µs | 74,3 µs | 6,58 ms | 642 µs | – | – |
| 10. Multithreading | 326 µs | 341 µs | 2,48 ms | 474 µs | 76 ms | – |
| 11. Positions miroirs | 393 µs | 531 µs | 3,54 ms | 649 µs | 94,1 ms | – |
| 12. Young Brothers Wait | 74,7 µs | 270 µs | 2,42 ms | 555 µs | 40,9 ms | 2,6 s |
| 13. Optimisations bas niveau | 7,01 µs | 56,1 µs | 1,15 ms | 154 µs | 26,1 ms | 1,33 s |
| 14. Moitié des coups si symétrie | 12 µs | 102 µs | 1,89 ms | 309 µs | 32,1 ms | 1,29 s |
| 15. Parité des menaces | 12,5 µs | 98,4 µs | 2,03 ms | 322 µs | 32,5 ms | – |
| 16. Coupures ETC | 12,8 µs | 106 µs | 2,03 ms | 376 µs | 34,9 ms | 1,1 s |

</details>
