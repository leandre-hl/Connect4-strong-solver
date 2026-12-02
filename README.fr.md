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

## Feuille de route

1. ~~Implémenter la représentation `Position` en bitboards.~~
2. ~~Implémenter negamax et alpha-bêta.~~
3. Améliorer les performances de recherche avec l'ordre des coups, une table de transposition, l'approfondissement itératif et la fenêtre nulle, l'élimination des coups perdants, le tri des coups et les bornes inférieures.
4. Ajouter un joueur en ligne de commande utilisant le solveur.

## Structure du projet

```text
connect4/
├── Makefile
├── bench/
│   ├── bench.sh
│   └── data/              (jeux de test, téléchargés avec `make data`)
├── include/
│   ├── game.h
│   ├── solver.h
│   └── user_interface.h
└── src/
    ├── game.c
    ├── main_play.c
    ├── main_solver.c
    ├── solver.c
    └── user_interface.c
```

- `src/game.c` : représentation par bitboards, coups légaux, mise à jour des positions et détection des victoires.
- `src/solver.c` : recherche negamax avec élagage alpha-bêta.
- `src/main_solver.c` : interface en ligne de commande suivant le protocole du benchmark.
- `src/user_interface.c` et `src/main_play.c` : affichage du plateau dans le terminal et partie à deux joueurs.
- `bench/bench.sh` : exécute les jeux de test, vérifie les scores, affiche les statistiques de performance et peut produire des fichiers CSV.
- `Makefile` : règles de compilation et cibles de benchmark.

## Compilation et exécution

Le projet utilise GCC et Make.

```bash
make            # compile le jeu et le solveur en mode Release optimisé
make solver     # compile uniquement le solveur
make run        # compile et lance une partie à deux joueurs
make debug      # compile les deux programmes avec -O0 et les sanitizers address/undefined
make clean      # supprime le dossier build/
```

L'exécutable du solveur est `build/release/c4solver`.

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
