# Brick

Construire avec des briques en réalité virtuelle, sans acheter les sets.

Brick est un atelier de briques en 3D construit pendant le hackathon XIDER (décembre 2026) sur les bibliothèques [evan](https://github.com/etib-corp/evan), [guillaume](https://github.com/etib-corp/guillaume), [utility](https://github.com/etib-corp/utility) et [maïs](https://github.com/etib-corp/mais). On pose les briques une à une sur une plaque. Elles s'emboîtent sur les tenons et tiennent comme de vraies briques : un mur bien croisé résiste à un séisme, alors qu'une tour d'une seule brique de large tombe dès qu'on la pousse. Une fois la construction finie, on la publie sur le site **Brick Explorer**. Les autres peuvent la regarder en 3D ou la refaire pas à pas dans l'appli.

Brick n'est affilié à aucune marque de jouets. Les pièces sont génériques et modélisées dans le code.

## Ce que fait l'appli

- **Construire** : neuf pièces (1x1, 1x2, 1x4, 2x2, 2x4, plaque 2x4, pente 2x2 pour les toits, brique ronde 1x1, tuile lisse 2x2), six couleurs, rotation par quart de tour. La brique fantôme suit la souris et se pose sur la pile la plus haute sous elle.
- **Outils de constructeur** : pipette (reprendre la pièce et la couleur d'une brique), pinceau (repeindre une brique), symétrie (chaque brique posée a sa jumelle de l'autre côté de la plaque), et un bouton « inspiration » qui fait tomber une construction au hasard, brique par brique (maison au toit en pente, tour rayée ou pyramide).
- **Pour le spectacle** : explosion autour du pointeur, ciel de nuit, et plateau tournant qui démarre tout seul après 12 secondes sans toucher à rien, comme une maquette en vitrine.
- **Défi chrono** : en mode « refaire », un chrono part à la première brique. À la fin, le temps est envoyé au classement de cette construction sur le site.
- **Emboîter, bien ou mal** : une brique posée normalement est reliée à celles qu'elle touche par ses tenons. La touche F pose une brique « mal emboîtée », décalée d'un demi-tenon : rien ne la retient.
- **Physique réelle** (Jolt Physics) : chaque liaison a une solidité qui grandit avec le nombre de tenons en contact. On peut pousser une brique, secouer la plaque (séisme) et voir les liaisons casser.
- **Partager** : F2 publie la construction sur le site Brick Explorer. Le site montre toutes les constructions, les affiche en 3D avec un curseur pour rejouer le montage, et donne la commande pour la refaire.
- **Refaire la construction d'un autre** : `--rebuild <adresse>` charge une construction partagée. La brique suivante clignote en blanc à sa place. La bonne pièce et la bonne couleur sont choisies pour toi, il reste à la poser au bon endroit.
- **De la vie** : briques en plastique brillant éclairées par un shader maison ([glsl/](glsl/)), ciel de coucher de soleil, table en bois, briques qui tombent en place avec un petit écrasement et un nuage de poussière, confettis quand on termine une construction, et des bruitages synthétisés par [tools/make_sounds.py](tools/make_sounds.py) (clic d'emboîtement, pop, choc, grondement du séisme, fanfare).
- **Démo automatique** : la touche M (ou `BRICK_DEMO=1`) construit un mur, une tour fine et une brique mal emboîtée, lance la physique, pousse la tour puis déclenche un séisme. Pratique pour une présentation.
- **Monuments** : [tools/landmarks.py](tools/landmarks.py) calcule en briques la Tour Eiffel, la pyramide de Gizeh, le Colisée (monuments du domaine public), un château fort et une fusée originale, dans [web/examples/](web/examples/). Une construction haute est recadrée automatiquement.

## Démarrage rapide

**1. Installer les prérequis** (une seule fois). Sous Ubuntu ou Debian :

```sh
sudo apt install cmake g++ python3-dev python3-tk glslang-tools libvulkan-dev vulkan-tools
bash tools/install_ubuntu_dependencies.sh
```

Il faut CMake 3.28 ou plus récent, un compilateur C++20, le SDK Vulkan avec `glslangValidator`, et Python 3.9 ou plus récent avec ses fichiers de développement (`python3-dev`) et Tkinter (`python3-tk`) pour le lanceur. Sur un autre système, voir le [README d'origine](docs/GETTING_STARTED_README.md).

**2. Compiler** (la première fois prend quelques minutes, le temps de télécharger les bibliothèques XIDER et Jolt Physics) :

```sh
cmake --preset default
cmake --build --preset default --parallel 8
```

**3. Lancer** :

```sh
python3 lancer.py
```

Une fenêtre propose les deux interfaces : **Brick** (construire, démo physique, Brick Explorer) et **Brick Chantier** (ouvrir la maison, l'immeuble ou le hangar, démo, suivi de chantier, plan d'architecte). Elle démarre le site toute seule, à l'adresse http://127.0.0.1:8787.

Pour une présentation, le bouton **Démonstration** de Brick Chantier montre tout le parcours en une minute : le plan d'architecte s'ouvre, la maquette se construit lot par lot avec deux erreurs et une réserve, le test sismique se lance, puis le rapport arrive sur le suivi de chantier.

Pour avoir le lanceur dans le menu des applications sous Linux :

```sh
sed "s|BRICK_ROOT|$PWD|g" tools/brick.desktop > ~/.local/share/applications/brick.desktop
```

`tools/tester.sh` fait la même chose dans un terminal.


## Deuxième usage : Brick Chantier, le suivi de chantier (BTP)

La même appli, avec les mêmes bibliothèques, répond à la piste BTP du hackathon : **prévenir les mauvaises constructions et suivre l'avancement d'un chantier**, pour le maçon, le conducteur de travaux et l'architecte. Les fonctions reprennent ce que les logiciels de chantier du marché mettent en avant (Fieldwire, Procore, Dalux) : réserves reliées à la maquette, avancement par lot, vue 3D du modèle et rapports.

```sh
./build/bin/brick --chantier web/examples/plans/maison.brick.json
BRICK_DEMO=chantier ./build/bin/brick --chantier web/examples/plans/hangar.brick.json
```

- **Plans d'architecte** : [tools/plans.py](tools/plans.py) génère une maison individuelle (dalle, murs avec porte et fenêtres, toit en pente), un immeuble R+2 (poteaux, dalles, façades percées) et un hangar logistique (grand portail, toiture). N'importe quelle construction du site peut aussi servir de plan.
- **Maquette sur la table** : le plan s'affiche en bleu sur la plaque (H le cache), une grue de chantier tourne à côté, et la prochaine brique à poser clignote en blanc.
- **Lots** : fondations, un lot par niveau, toiture. L'avancement de chaque lot est suivi, et une fanfare salue chaque lot terminé.
- **Contrôle qualité en direct** : chaque brique posée est comparée au plan. Une brique **hors plan, de la mauvaise couleur ou mal emboîtée devient rouge** (malfaçon). Une brique qui ne repose sur rien alors que le plan prévoit un appui, par exemple posée avant le mur du dessous, devient **orange (porte-à-faux)**.
- **Réserves** : U plante un drapeau numéroté sur la maquette, comme une réserve dans un logiciel de chantier.
- **Vues** : 7 passe de la vue réelle à la vue **par lot** (une couleur par lot), puis à la vue **par statut** (vert conforme, rouge malfaçon, orange porte-à-faux). 9 et 0 font une **coupe** en hauteur pour regarder dans le bâtiment.
- **Test de solidité** : T lance un séisme et compte les liaisons qui cèdent.
- **Journal** : chaque événement est daté depuis l'ouverture du chantier.
- **Rapport** : F3 produit un rapport HTML imprimable (avancement global et par lot, malfaçons, réserves, test de solidité, journal) dans `~/Brick/rapports/`, avec le JSON à côté. Il est envoyé au **tableau de bord Suivi de chantier** du site (`/chantiers`), qui montre tous les chantiers, leur maquette 3D colorée par statut, une coupe, les tableaux et une mise en page A4.
- **Démo** : M en mode chantier, ou `BRICK_DEMO=chantier`, fait construire le chantier tout seul avec deux erreurs et une réserve, lance le test de solidité et envoie le rapport.

Dans un casque, la maquette apparaîtrait à taille réelle sur le terrain : chaque ouvrier verrait l'élément suivant à poser, et le conducteur de travaux planterait ses réserves à la main.

## Commandes (clavier et souris)

| Touche | Action |
| --- | --- |
| Clic gauche | poser la brique |
| X ou Suppr | enlever la brique sous le curseur |
| R | tourner d'un quart de tour |
| Tab ou molette | changer de pièce |
| 1 à 6 | couleur : rouge, bleu, jaune, vert, blanc, noir |
| F | mode mal emboîté (la brique tombera) |
| Z | annuler la dernière brique |
| G | lancer ou arrêter la physique (l'arrêt remet tout en place) |
| P | pousser la brique sous le curseur |
| T | séisme |
| N | nouvelle construction |
| F1 | sauvegarder dans `~/Brick/builds` |
| L | recharger la dernière sauvegarde |
| F2 | publier sur Brick Explorer (la page s'ouvre dans le navigateur) |
| B | ouvrir Brick Explorer dans le navigateur |
| M | démo automatique |
| C | pipette |
| V | repeindre la brique sous le curseur |
| Y | symétrie |
| I | inspiration : une construction au hasard |
| K | explosion |
| J | jour ou nuit |
| O | plateau tournant |
| - et = | dézoomer, zoomer |
| H | chantier : montrer ou cacher le plan |
| F3 | chantier : rapport HTML, envoyé au suivi de chantier du site |
| U | chantier : planter une réserve |
| 7 | chantier : vue réelle, par lot, par statut |
| 9 et 0 | chantier : baisser ou remonter la coupe |
| M | chantier : démo automatique du chantier |
| Clic droit + glisser, W A S D Q E | caméra (celle d'evan) |

## Lancer à la main (sans le lanceur)

Une fois compilé (voir le démarrage rapide) :

```sh
./build/bin/brick
```

Le site, dans un autre terminal (Python standard, sans dépendance) :

```sh
python3 web/server.py
```

Il écoute sur http://127.0.0.1:8787 et contient trois constructions d'exemple. L'appli publie à cette adresse par défaut. Variables utiles : `BRICK_SERVER` (adresse du site), `BRICK_AUTHOR` (ton nom sur le site), `BRICK_NAME` (nom de la construction).

Refaire une construction du site :

```sh
./build/bin/brick --rebuild http://127.0.0.1:8787/api/builds/<id>
```

`--open <adresse ou fichier>` l'affiche directement, sans le pas à pas.

Pour vérifier l'appli sans personne devant : `BRICK_DEMO=1` lance la démo, `BRICK_KEYS="1:I,6:K"` appuie sur des touches à des instants donnés (`#` pour F3), `BRICK_CLICK="560,420"` fait un clic, et `tools/shot.sh capture.png 8` prend une capture de la fenêtre.

Sur un bureau Wayland, si la fenêtre ne s'ouvre pas, lance-la par XWayland : `env -u WAYLAND_DISPLAY ./build/bin/brick`.

## Comment les bibliothèques XIDER sont utilisées

| Bibliothèque | Rôle dans Brick | Où |
| --- | --- | --- |
| evan | rendu Vulkan de la plaque et des briques, une transformation par objet mise à jour à chaque image, caméra, événements souris et clavier | [platforms/desktop/Workshop.cpp](platforms/desktop/Workshop.cpp), [platforms/desktop/main.cpp](platforms/desktop/main.cpp) |
| guillaume | panneau d'interface : titre, aide des commandes, ligne d'état | [src/scenes/HomeScene.cpp](src/scenes/HomeScene.cpp) |
| utility | maillages, sommets colorés, rayon de la caméra vers le pointeur (`viewPointToRay`), événements | [platforms/desktop/Workshop.cpp](platforms/desktop/Workshop.cpp) |
| maïs | script Python : sauvegarde, chargement, publication et téléchargement des constructions, dans un thread pour ne jamais bloquer l'image | [scripts/app.py](scripts/app.py), [src/scripting/](src/scripting/) |

Le C++ et le Python s'échangent la construction sous forme de texte, une brique par ligne (`pièce x y z rotation couleur mal_emboîtée`), par la structure `BrickBridge` de [src/scripting/Services.hpp](src/scripting/Services.hpp).

## Organisation

```text
src/brick/Brick.hpp          le modèle : pièces, grille, unités, transformation au repos
src/brick/Physics.*          la physique (Jolt) : corps, liaisons, rupture, poussée, séisme
platforms/desktop/Workshop.* l'atelier : maillages, sélection à la souris, pose, démo
platforms/desktop/main.cpp   l'hôte : boucle d'images, branchement des événements
scripts/app.py               fichiers et réseau (maïs)
web/                         le site Brick Explorer (serveur Python + page three.js)
tools/shot.sh                capture d'écran de l'appli, pour vérifier le rendu
```

Unités : une unité = un pas de tenon (8 mm). Une plaque fait 0,4 unité de haut, une brique trois plaques. La plaque de base fait 24 × 24 tenons.

## Format d'une construction (`brick-build/1`)

```json
{
  "format": "brick-build/1",
  "name": "Petite maison",
  "author": "Ethaniel",
  "created": "2026-12-06T16:00:00Z",
  "bricks": [
    { "part": "2x4", "x": 0, "y": 0, "z": 0, "rot": 0, "color": "#c91a09" },
    { "part": "1x1", "x": 3, "y": 3, "z": 1, "rot": 90, "color": "#0055bf", "loose": true }
  ]
}
```

`x` et `z` sont en tenons, `y` en plaques. L'ordre des briques est l'ordre de montage. Le détail de l'API du site est dans [web/README.md](web/README.md).

## Limites connues et suite

- Desktop seulement pour l'instant. L'hôte Android d'origine (casque Meta) n'intègre pas encore l'atelier. La prochaine étape : saisir les briques avec la main grâce aux événements de pincement d'utility et de guillaume.
- Les pièces sont des boîtes à tenons générées dans le code. Charger les pièces de la bibliothèque libre [LDraw](https://www.ldraw.org/) (licence CC BY) permettrait de refaire de vrais modèles.
- Le shader de maillage fourni avec guillaume ignore la transformation des objets ([etib-corp/guillaume#283](https://github.com/etib-corp/guillaume/issues/283)) : le build compile à la place celui des exemples d'evan.
- Pas de comptes utilisateurs sur le site : c'est une démo locale.

## Crédits

- Point de départ : [etib-corp/getting-started](https://github.com/etib-corp/getting-started) (MIT, ETIB Corporation).
- Physique : [Jolt Physics](https://github.com/jrouwe/JoltPhysics) v5.3.0 (MIT, Jorrit Rouwe).
- Shader de maillage : exemples d'[evan](https://github.com/etib-corp/evan) (MIT).
- Vue 3D du site : [three.js](https://threejs.org/) (MIT).

Licence MIT, voir [LICENSE](LICENSE).
