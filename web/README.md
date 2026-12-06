<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 Ethaniel -->

# Brick Explorer

Brick Explorer est le site communautaire de Brick. Quand on termine une construction dans l'appli, on la publie ici. Sur le site, on parcourt les constructions partagées, on les regarde en 3D dans le navigateur, on rejoue le montage brique par brique, et on peut les refaire dans l'appli.

## Lancer le serveur

Il faut seulement Python 3, sans aucune dépendance à installer.

```sh
python3 web/server.py                 # http://0.0.0.0:8787/
python3 web/server.py --port 9000 --host 127.0.0.1
python3 web/server.py --data /tmp/builds   # autre dossier de stockage
```

Les constructions sont enregistrées en JSON dans `web/data/`, à raison d'un fichier par construction. Les likes et les scores du défi chrono sont rangés dans le même fichier (`likes`, `scores`). Au démarrage :

- si le dossier est vide, le serveur crée trois exemples (« Petite maison », « Tour », « Voiture ») ;
- s'il y a ensuite moins de 6 constructions, il ajoute « Chalet » (toit en pentes), « Fusée » (briques rondes) et « Jardin » (dalles), chacune seulement si aucune construction ne porte déjà ce nom.

La vue 3D et les photos des cartes utilisent three.js 0.160.0, chargé depuis cdn.jsdelivr.net. Le navigateur doit donc avoir accès à Internet et à WebGL. Sans WebGL, les cartes gardent une petite icône de couleurs.

## Pages

| URL | Contenu |
|-----|---------|
| `/` | Explorer : « Construction du jour » en haut (choisie selon la date, la même pour tout le monde ce jour-là), bouton « Au hasard », recherche par nom ou auteur, tri (récentes, plus aimées, anciennes, plus de briques), filtres par taille (petites ≤ 15 briques, moyennes 16 à 30, grandes 31 et plus), cœur sur chaque carte |
| `/build/<id>` | Vue 3D avec rotation automatique (elle s'arrête dès qu'on fait tourner la vue, un bouton la relance), curseur des étapes, cœur, « Partager » (copie l'adresse de la page), « Refaire dans l'appli », « Télécharger le fichier », encadré « Défi chrono » avec les 10 meilleurs temps |

Chaque carte de l'Explorer montre une vraie photo 3D de la construction. Elle est rendue dans le navigateur par un seul `WebGLRenderer` hors écran, une carte après l'autre, puis gardée dans le `localStorage` (clé `brick-thumb-v2-<id>`) pour ne pas la refaire à la visite suivante. Les ids déjà aimés sont aussi gardés dans le `localStorage` (clé `brick-liked`), ce qui empêche un même navigateur d'aimer deux fois. Ce n'est pas une vraie protection : vider le stockage permet d'aimer à nouveau.

## API

Toutes les réponses de `/api` portent l'en-tête `Access-Control-Allow-Origin: *`.

| Méthode | Route | Réponse |
|---------|-------|---------|
| GET | `/api/builds` | `{"builds":[{"id","name","author","created","brick_count","colors","likes","best_seconds"}]}`, les plus récentes d'abord. `colors` contient jusqu'à 5 couleurs, `best_seconds` vaut le meilleur temps du défi chrono ou `null` |
| GET | `/api/builds/<id>` | La construction complète, avec `id`, `likes` et `best_seconds` en plus (la liste des scores n'y est pas). 404 si elle n'existe pas |
| POST | `/api/builds` | Corps : une construction `brick-build/1`. 201 `{"id":"<8 hex>","url":"/build/<id>"}`, 400 `{"error":"..."}` si elle est invalide, 413 au-delà de 2 Mo. Les champs `likes` et `scores` envoyés sont ignorés : une nouvelle construction part de zéro |
| POST | `/api/builds/<id>/like` | Ajoute un like. Corps facultatif, ignoré. 200 `{"likes": n}`, 404 si l'id n'existe pas |
| GET | `/api/builds/<id>/scores` | `{"scores":[{"name","seconds","date"}]}`, le meilleur temps d'abord. 404 si l'id n'existe pas |
| POST | `/api/builds/<id>/scores` | Corps : `{"name": "...", "seconds": 83.4}`. 201 `{"rank": n}` (1 = meilleur temps), 400 si le corps est invalide, 404 si l'id n'existe pas, 413 au-delà de 4 Ko |

L'id est toujours 8 caractères hexadécimaux en minuscules. Les likes et les scores passent par un verrou : deux requêtes en même temps ne perdent rien.

Règles des scores :

- `name` est une chaîne de 30 caractères au plus, les espaces en trop sont retirés, « Anonyme » par défaut ;
- `seconds` est un nombre (entier ou décimal, pas une chaîne ni un booléen) entre 1 et 36000, arrondi au centième ;
- le serveur ajoute `date` et garde les 20 meilleurs temps. À temps égal, le plus ancien passe devant.

C'est l'appli qui chronomètre : lancée avec `--rebuild`, elle mesure le temps du montage puis envoie le score sur cette route.

```sh
curl -X POST http://localhost:8787/api/builds/<id>/like
curl -X POST http://localhost:8787/api/builds/<id>/scores -H 'Content-Type: application/json' \
  -d '{"name":"Ethaniel","seconds":83.4}'
curl http://localhost:8787/api/builds/<id>/scores
```

Règles de validation du POST d'une construction :

- `format` doit valoir `"brick-build/1"` ;
- `bricks` est une liste de 1 à 5000 briques ;
- chaque brique a une `part` parmi `1x1`, `1x2`, `1x4`, `2x2`, `2x4`, `plate2x4`, `slope2x2`, `round1x1`, `tile2x2`, des entiers `x`, `y`, `z`, une rotation `rot` parmi 0, 90, 180 ou 270, et une couleur `color` au format `#rrggbb` ;
- le booléen facultatif `loose: true` (brique mal emboîtée, que l'appli laisse tomber) est conservé ;
- `name` fait au plus 60 caractères, `author` au plus 40 (par défaut « Anonyme ») ;
- si `created` est absent, le serveur met l'heure actuelle.

Exemple :

```sh
curl -X POST http://localhost:8787/api/builds -H 'Content-Type: application/json' \
  -d '{"format":"brick-build/1","name":"Maison","author":"Ethaniel",
       "bricks":[{"part":"2x4","x":0,"y":0,"z":0,"rot":0,"color":"#c91a09"}]}'
```

## Suivi de chantier (BTP)

En mode chantier, l'appli suit la construction d'un plan et envoie à la fin un rapport `brick-site/1`. Le site le présente comme un logiciel de suivi de chantier.

| URL | Contenu |
|-----|---------|
| `/chantiers` | Indicateurs globaux (nombre de chantiers, avancement moyen, malfaçons ouvertes, réserves) puis une carte par chantier : anneau d'avancement, briques posées, puces malfaçons, réserves, porte-à-faux, résultat du test sismique, durée (mm:ss) |
| `/chantier/<id>` | Indicateurs du chantier, planning des phases en barres, maquette 3D (plan à réaliser en bleu translucide, briques posées dans leur couleur, malfaçons en rouge, porte-à-faux en orange) avec les vues « Plan », « Réalisé », « Défauts seulement » et un curseur de coupe qui masque les briques au-dessus d'un niveau, tableaux des malfaçons et des réserves, journal de chantier, boutons « Télécharger le rapport (JSON) » et « Imprimer » (feuille de style A4, la vue 3D y est remplacée par une image fixe) |

L'Explorer a un lien « Chantiers » dans son en-tête. Les rapports sont rangés dans `web/data/sites/<id>.json`. Si ce dossier est vide au démarrage, le serveur ajoute un exemple, « Maison individuelle » (56 briques, environ 57 % réalisé, 2 malfaçons, 1 réserve, 1 porte-à-faux, test sismique fait).

| Méthode | Route | Réponse |
|---------|-------|---------|
| GET | `/api/sites` | `{"sites":[{"id","name","author","created","progress","built","total","defects","reserves","unsupported","quake","elapsed_seconds","phase_count"}]}`, les plus récents d'abord, sans `plan`, `placed` ni les listes |
| GET | `/api/sites/<id>` | Le rapport complet avec son `id`. 404 s'il n'existe pas |
| POST | `/api/sites` | Corps : un rapport `brick-site/1`. 201 `{"id":"<8 hex>","url":"/chantier/<id>"}`, 400 `{"error":"..."}` s'il est invalide, 413 au-delà de 4 Mo |

Règles de validation du POST d'un rapport (toute erreur donne un 400 qui nomme le champ) :

- `format` doit valoir `"brick-site/1"` ;
- `name` : chaîne de 60 caractères au plus (« Sans titre » si vide), `author` : 40 au plus (« Anonyme » si vide), `created` : chaîne de 40 caractères au plus (l'heure actuelle si absente) ;
- `progress` : entier de 0 à 100 ; `built`, `total`, `defects`, `reserves`, `unsupported` : entiers positifs, avec `built` ≤ `total` ;
- `quake` : objet `{"done": booléen, "broken": entier positif}` ;
- `elapsed_seconds` : nombre (pas une chaîne ni un booléen) entre 0 et 3 600 000 ;
- `phases` : au plus 20 objets `{"name" (40 caractères max), "built", "total"}` avec `built` ≤ `total` ;
- `defect_list` : au plus 200 objets `{"part", "x", "y", "z", "reason" (80 caractères max)}` ;
- `reserve_list` : au plus 200 objets `{"id", "x", "y", "z", "note" (200 caractères max)}` ;
- `events` : au plus 300 objets `{"t" (secondes, nombre positif), "text" (200 caractères max)}` ;
- `plan` : liste de 1 à 5000 briques au format `brick-build/1`, avec un `status` facultatif `"built"` ou `"missing"` ;
- `placed` : liste de 0 à 5000 briques au format `brick-build/1`, avec un `status` `"ok"`, `"defect"` ou `"unsupported"` (`"ok"` si absent).

Les booléens ne passent jamais pour des entiers. Les clés inconnues sont ignorées et ne sont pas enregistrées.

```sh
curl http://localhost:8787/api/sites
curl -X POST http://localhost:8787/api/sites -H 'Content-Type: application/json' --data-binary @rapport.json
```

## Géométrie

`x` et `z` se comptent en tenons (pas de 8 mm), `y` en hauteurs de plaque (3,2 mm). Une brique occupe les cases `[x, x+w) × [z, z+d)`, avec `(w, d) = (W, D)` pour une rotation de 0 ou 180 et `(D, W)` pour 90 ou 270. La rotation tourne la pièce autour de l'axe vertical +y, autour du centre de son emprise, comme dans l'appli. L'ordre du tableau `bricks` est l'ordre de montage.

| Pièce | W × D | Hauteur (plaques) | Dessus |
|-------|-------|-------------------|--------|
| `1x1`, `1x2`, `1x4`, `2x2`, `2x4` | comme le nom | 3 | un tenon par case |
| `plate2x4` | 2 × 4 | 1 | un tenon par case |
| `slope2x2` | 2 × 2 | 3 | pente, voir plus bas |
| `round1x1` | 1 × 1 | 3 | cylindre de 1 tenon de diamètre, un tenon |
| `tile2x2` | 2 × 2 | 1 | lisse, sans tenon |

`slope2x2` est un coin. Avant rotation, la rangée `z ∈ [0, 1)` a toute la hauteur (3 plaques) et porte une rangée de 2 tenons. Le dessus descend ensuite en pente jusqu'à 1 plaque de haut en `z = 2`. Avec `rot = 0` la pente descend donc vers +z, avec 90 vers +x, avec 180 vers −z et avec 270 vers −x.

## Refaire une construction

La page d'une construction affiche la commande à lancer depuis le dossier de l'appli :

```sh
./build/bin/brick --rebuild http://<hôte>/api/builds/<id>
```
