[🇫🇷 Français](README.fr.md) | [🇬🇧 English](README.md)

# Puissance 4 — Solveur fort

Un solveur de Puissance 4 écrit en C, suivant le tutoriel de Pascal Pons [Solving Connect 4: How to Build a Perfect AI](http://blog.gamesolver.org/solving-connect-four/).

## État actuel

- **Terminé :** représentation du plateau 7 × 6 par bitboards de 64 bits (avec un bit sentinelle par colonne).
- **Terminé :** génération des coups, mise à jour des positions et détection des victoires avec les bitboards.
- **Terminé :** recherche negamax.
- **Terminé :** élagage alpha-bêta, avec les modes score exact (`strong`) et victoire/nul/défaite (`weak`).
- **Disponible :** solveur en ligne de commande et lanceur de benchmark compatibles avec le protocole de test de Pascal Pons.

Le solveur explore récursivement les coups légaux. Negamax change de point de vue à chaque demi-coup : le score de l'enfant est donc opposé. Alpha-bêta transmet à l'enfant la fenêtre `[-beta, -alpha]` et interrompt l'exploration d'une branche lorsque `alpha >= beta`.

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
18. Bibliothèque d'ouvertures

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
    ├── main_solver.c      (interface en ligne de commande suivant le protocole du benchmark)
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

Le solveur peut utiliser plusieurs threads (ABDADA avec « Young Brothers Wait » sur une table de transposition partagée sans verrou ; voir [parallel_solver.h](include/parallel_solver.h)). Le résultat est identique à celui du solveur séquentiel. Les threads sont créés une seule fois et ne sont réveillés que si une position demande plus d'un millier de nœuds : les positions faciles ne coûtent donc pas plus cher qu'avec le solveur séquentiel.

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
make run-ai ARGS="--exact"          # affiche le score exact de chaque coup (plus lent)
make run                            # deux joueurs humains
```

Entrez un numéro de colonne (`0`-`6`) à votre tour. Après chaque coup, le solveur affiche son évaluation de chaque colonne (positif = le joueur au trait gagne, négatif = il perd). Contre le solveur, vous pouvez aussi taper `s` au lieu d'une colonne : le solveur affiche alors la même évaluation pour vos propres coups, puis vous choisissez votre coup. Le solveur utilise toujours le mode fort : il joue donc parfaitement, mais les premiers coups d'une partie peuvent prendre plusieurs minutes à résoudre (beaucoup moins avec `-j 8`) ; les suivants sont rapides.

Pour gagner du temps, seul le coup choisi est résolu exactement. Le solveur résout d'abord une colonne centrale, puis teste chaque autre coup par une seule recherche à fenêtre nulle (« bat-il le meilleur score trouvé ? ») et ne le résout exactement que si c'est le cas. Un coup qui ne bat pas le meilleur score est affiché avec un majorant, par exemple `≤ -2`. C'est 1,5 à 10 fois plus rapide que de résoudre tous les coups, et le coup choisi est le même. Avec `--exact`, tous les scores sont exacts.

## Benchmark

Le benchmark suit le protocole de test de Pascal Pons. Chaque fichier contient des positions sous forme de séquences de colonnes jouées (`1` = colonne la plus à gauche, par exemple `4453`), ainsi que leurs scores attendus. Le solveur lit une position par ligne sur l'entrée standard et écrit :

```text
<position> <score> <noeuds_explores> <temps_en_microsecondes>
```

Le lanceur compare le score calculé au score attendu. En mode strong, le score doit correspondre exactement ; en mode weak, seul son signe (victoire, nul ou défaite) est vérifié.

### Cibles Make

```bash
make data                                      # télécharge les six jeux de test dans bench/data/
make bench                                     # lance tous les jeux de test disponibles
make bench LIMIT=100                           # ne teste que les 100 premières positions de chaque jeu
make bench SET=End-Easy LIMIT=100              # teste 100 positions d'un seul jeu
make bench SET=Begin-Hard                      # teste tout le jeu Begin-Hard
make bench WEAK=1                              # vérifie seulement victoire/nul/défaite (passe -w au solveur)
make bench THREADS=8                           # lance le solveur avec 8 threads
make bench STEP=2 LABEL="alpha-beta"           # enregistre l'étape du tutoriel et un commentaire libre
make bench RESULTS=bench/alpha-beta.csv        # choisit le fichier CSV récapitulatif
make bench PERPOS=bench/per_position.csv       # enregistre aussi le résultat de chaque position
```

`SET` accepte les alias suivants (ou les noms de fichiers de test correspondants) :

| Alias | Fichier de test |
|---|---|
| `End-Easy` | `Test_L3_R1` |
| `Middle-Easy` | `Test_L2_R1` |
| `Middle-Medium` | `Test_L2_R2` |
| `Begin-Easy` | `Test_L1_R1` |
| `Begin-Medium` | `Test_L1_R2` |
| `Begin-Hard` | `Test_L1_R3` |

`LIMIT` s'applique à chaque jeu de test sélectionné, et non au nombre total de positions. Sans `SET`, les six jeux de test sont exécutés. Les données de test peuvent être téléchargées à nouveau avec `make data`.

### Comprendre les résultats

Le tableau récapitulatif affiche, pour chaque jeu de test :

- **Done :** nombre de positions traitées / nombre total de positions attendues.
- **Errors :** nombre de scores incorrects (ou de lignes de sortie qui ne correspondent pas aux positions attendues).
- **Mean time :** temps moyen de résolution par position.
- **Mean nb pos :** nombre moyen de nœuds de recherche explorés par position.
- **K pos/s :** débit de recherche en milliers de nœuds par seconde (malgré le nom abrégé de la colonne, il s'agit bien d'un débit de nœuds).

Un benchmark réussi traite toutes les positions sélectionnées et affiche zéro erreur. Le programme renvoie un code de sortie non nul si un score est incorrect, si la sortie est incomplète ou si des lignes supplémentaires sont produites.

Le fichier récapitulatif par défaut est `bench/results.csv`. Chaque exécution ajoute une ligne par jeu de test ; les champs sont séparés par `;`, ce qui permet d'ouvrir le fichier dans Excel ou LibreOffice. `PERPOS` produit un fichier séparé contenant une ligne par position, avec les scores attendu et calculé, le nombre de nœuds et le temps de résolution.

### Lancer directement le script de benchmark

Il est également possible de se passer de Make et d'appeler directement le script :

```bash
bench/bench.sh -h
bench/bench.sh -n 100 End-Easy
bench/bench.sh -w -n 100 Begin-Hard
bench/bench.sh -s build/release/c4solver -o bench/results.csv -e 2 -l "alpha-beta"
```

Options utiles : `-n` limite le nombre de positions par jeu de test, `-t` fixe une limite de temps en secondes par jeu de test, `-w` active le mode weak, `-o` choisit le fichier CSV récapitulatif, `-p` enregistre les résultats position par position, `-e` indique l'étape du tutoriel et `-l` ajoute un commentaire libre.
