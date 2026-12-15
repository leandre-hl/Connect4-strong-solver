[🇫🇷 Français](README.fr.md) | [🇬🇧 English](README.md)

# Puissance 4 — Solveur fort

Un solveur de Puissance 4 écrit en C, suivant le tutoriel de Pascal Pons [Solving Connect 4: how to build a perfect AI](http://blog.gamesolver.org/solving-connect-four/).

## État actuel

- **Terminé :** représentation du plateau 7 × 6 par bitboards de 64 bits (avec un bit sentinelle par colonne).
- **Terminé :** génération des coups, mise à jour des positions et détection des victoires avec les bitboards.
- **Terminé :** recherche negamax.
- **Terminé :** élagage alpha-bêta, avec les modes score exact (strong) et résultat victoire/nul/défaite (weak).
- **Disponible :** solveur en ligne de commande et lanceur de benchmark compatibles avec le protocole de test de Pascal Pons.

Le solveur explore récursivement les coups légaux. Negamax change le point de vue à chaque demi-coup : le score de l'enfant est donc opposé. Alpha-bêta transmet à l'enfant la fenêtre `[-beta, -alpha]` et interrompt l'exploration d'une branche lorsque `alpha >= beta`.

## Roadmap

1. ~~Implement the `Position` representation using bitboards.~~
2. ~~Implement negamax and alpha-beta pruning.~~
3. Improve search performance with ~~move ordering~~, ~~a transposition table~~, ~~iterative deepening and null-window search~~, ~~losing move pruning~~, ~~improved move ordering~~, ~~transposition table optimization~~, and lower bounds in the transposition table.
4. Add a command-line player powered by the solver.

## Structure du projet

```text
connect4/
├── Makefile               (règles de compilation et cibles de benchmark)
├── bench/
│   ├── bench.sh           (exécute les jeux de test, vérifie les scores, affiche les statistiques de performance et peut produire des fichiers CSV)
│   └── data/              (jeux de test, téléchargés avec `make data`)
├── include/
│   ├── ai_player.h
│   ├── game.h
│   ├── move_ordering.h
│   ├── parallel_solver.h
│   ├── solver.h
│   └── user_interface.h
└── src/
    ├── ai_player.c        (adversaire informatique basé sur le solveur)
    ├── game.c             (représentation par bitboards, coups légaux, mise à jour des positions et détection des victoires)
    ├── main_play.c
    ├── main_solver.c      (nterface en ligne de commande suivant le protocole du benchmark)
    ├── move_ordering.c
    ├── parallel_solver.c  (solveur multithread)
    ├── solver.c
    └── user_interface.c   (affichage du plateau dans le terminal et partie à deux joueurs)
```

## Compilation et exécution

Le projet utilise GCC et Make.

```bash
make            # compile le jeu et le solveur en mode Release optimisé
make solver     # compile uniquement le solveur
make run        # compile et lance une partie à deux joueurs
make run-ai     # compile et lance une partie contre le solveur
make debug      # compile les deux programmes avec -O0 et les sanitizers address/undefined
make clean      # supprime le dossier build/
```

L'exécutable du solveur est `build/release/c4solver`.

## Multithreading

Le solveur peut utiliser plusieurs threads (table de transposition partagée, chaque thread testant un score différent ; voir [parallel_solver.h](include/parallel_solver.h)). Le résultat est identique à celui du solveur séquentiel. C'est utile uniquement sur les positions difficiles (environ 8 threads est une bonne valeur) ; sur les faciles, la création des threads coûte plus qu'elle ne rapporte.

```bash
build/release/c4solver < positions.txt          # séquentiel (par défaut)
build/release/c4solver -j 8 < positions.txt     # 8 threads
build/release/c4solver -w -j 8 < positions.txt  # mode weak, 8 threads
make bench SET=Begin-Medium LIMIT=20 THREADS=8  # benchmark avec 8 threads
```

## Jouer contre le solveur

```bash
make run-ai                         # vous êtes JAUNE et jouez en premier
make run-ai ARGS="--second"         # le solveur joue en premier, vous êtes ROUGE
make run-ai ARGS="-j 8"             # le solveur utilise 8 threads
make run                            # deux joueurs humains
```

Entrez un numéro de colonne (`0`-`6`) à votre tour. Après chaque coup, le solveur affiche son évaluation de chaque colonne (positif = le joueur au trait gagne, négatif = il perd). Le solveur utilise toujours le solveur fort : il joue donc parfaitement, mais les premiers coups d'une partie peuvent prendre des minutes à résoudre (beaucoup moins avec `-j 8`) ; les suivants sont rapides.

## Benchmark

Le benchmark suit le protocole de test de Pascal Pons. Chaque fichier contient des positions sous forme de séquences de colonnes jouées (`1` = colonne la plus à gauche, par exemple `4453`) ainsi que leurs scores attendus. Le solveur lit une position par ligne sur l'entrée standard et écrit :

```text
<position> <score> <noeuds_explores> <temps_en_microsecondes>
```

Le lanceur compare le score obtenu au score attendu. En mode strong, le score doit correspondre exactement ; en mode weak, seul son signe (victoire, nul ou défaite) est vérifié.

### Cibles Make

```bash
make data                                      # télécharge les six jeux de test dans bench/data/
make bench                                    # lance tous les jeux de test disponibles
make bench LIMIT=100                          # ne teste que les 100 premières positions de chaque jeu
make bench SET=End-Easy LIMIT=100              # teste 100 positions d'un seul jeu
make bench SET=Begin-Hard                      # teste tout le jeu Begin-Hard
make bench WEAK=1                              # vérifie seulement victoire/nul/défaite (passe -w au solveur)
make bench THREADS=8                            # lance le solveur avec 8 threads
make bench STEP=2 LABEL="alpha-beta"           # enregistre l'étape du tutoriel et un commentaire libre
make bench RESULTS=bench/alpha-beta.csv        # choisit le fichier CSV récapitulatif
make bench PERPOS=bench/per_position.csv       # enregistre aussi le résultat de chaque position
```

`SET` accepte les alias suivants (ou les noms de fichiers correspondants) :

| Alias | Fichier de test |
|---|---|
| `End-Easy` | `Test_L3_R1` |
| `Middle-Easy` | `Test_L2_R1` |
| `Middle-Medium` | `Test_L2_R2` |
| `Begin-Easy` | `Test_L1_R1` |
| `Begin-Medium` | `Test_L1_R2` |
| `Begin-Hard` | `Test_L1_R3` |

`LIMIT` s'applique à chaque jeu sélectionné, et non au nombre total de positions. Sans `SET`, les six jeux sont exécutés. Les données de test peuvent être téléchargées à nouveau avec `make data`.

### Comprendre les résultats

Le tableau récapitulatif affiche, pour chaque jeu :

- **Done :** nombre de positions traitées / nombre de positions attendues.
- **Errors :** nombre de scores incorrects (ou de lignes de sortie mal alignées avec les positions attendues).
- **Mean time :** temps moyen de résolution par position.
- **Mean nb pos :** nombre moyen de nœuds de recherche explorés par position.
- **K pos/s :** débit de recherche en milliers de nœuds par seconde (malgré le nom abrégé de la colonne, il s'agit bien d'un débit de nœuds).

Un benchmark réussi traite toutes les positions sélectionnées et affiche zéro erreur. Le code de retour du programme est non nul si un score est incorrect, si la sortie est incomplète ou si des lignes supplémentaires sont produites.

Le fichier récapitulatif par défaut est `bench/results.csv`. Chaque exécution ajoute une ligne par jeu ; le séparateur est `;`, ce qui permet de l'ouvrir dans Excel ou LibreOffice. `PERPOS` produit un fichier séparé contenant une ligne par position, avec les scores attendu et obtenu, le nombre de nœuds et le temps de calcul.

### Lancer directement le script de benchmark

Il est également possible de contourner Make et d'appeler directement le script :

```bash
bench/bench.sh -h
bench/bench.sh -n 100 End-Easy
bench/bench.sh -w -n 100 Begin-Hard
bench/bench.sh -s build/release/c4solver -o bench/results.csv -e 2 -l "alpha-beta"
```

Options utiles : `-n` limite le nombre de positions par jeu, `-t` fixe une limite de temps en secondes par jeu, `-w` active le mode weak, `-o` choisit le CSV récapitulatif, `-p` enregistre les résultats position par position, `-e` indique l'étape du tutoriel et `-l` ajoute un commentaire.
