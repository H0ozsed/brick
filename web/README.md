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

Les constructions sont enregistrées en JSON dans `web/data/`, à raison d'un fichier par construction. Si ce dossier est vide au démarrage, le serveur crée trois exemples (« Petite maison », « Tour », « Voiture »).

La vue 3D utilise three.js 0.160.0, chargé depuis cdn.jsdelivr.net. Le navigateur doit donc avoir accès à Internet.

## Pages

| URL | Contenu |
|-----|---------|
| `/` | Explorer : cartes des constructions, recherche par nom ou auteur, tri |
| `/build/<id>` | Vue 3D, curseur des étapes, « Voir en 3D », « Refaire dans l'appli », « Télécharger le fichier » |

## API

Toutes les réponses de `/api` portent l'en-tête `Access-Control-Allow-Origin: *`.

| Méthode | Route | Réponse |
|---------|-------|---------|
| GET | `/api/builds` | `{"builds":[{"id","name","author","created","brick_count","colors"}]}`, les plus récentes d'abord, `colors` contient jusqu'à 5 couleurs |
| GET | `/api/builds/<id>` | La construction complète telle qu'elle est stockée, avec `id` en plus. 404 si elle n'existe pas |
| POST | `/api/builds` | Corps : une construction `brick-build/1`. 201 `{"id":"<8 hex>","url":"/build/<id>"}`, 400 `{"error":"..."}` si elle est invalide, 413 au-delà de 2 Mo |

Règles de validation du POST :

- `format` doit valoir `"brick-build/1"` ;
- `bricks` est une liste de 1 à 5000 briques ;
- chaque brique a une `part` parmi `1x1`, `1x2`, `1x4`, `2x2`, `2x4`, `plate2x4`, des entiers `x`, `y`, `z`, une rotation `rot` parmi 0, 90, 180 ou 270, et une couleur `color` au format `#rrggbb` ;
- `name` fait au plus 60 caractères, `author` au plus 40 (par défaut « Anonyme ») ;
- si `created` est absent, le serveur met l'heure actuelle.

Exemple :

```sh
curl -X POST http://localhost:8787/api/builds -H 'Content-Type: application/json' \
  -d '{"format":"brick-build/1","name":"Maison","author":"Ethaniel",
       "bricks":[{"part":"2x4","x":0,"y":0,"z":0,"rot":0,"color":"#c91a09"}]}'
```

## Géométrie

`x` et `z` se comptent en tenons (pas de 8 mm), `y` en hauteurs de plaque (3,2 mm). Une brique occupe les cases `[x, x+w) × [z, z+d)`, avec `(w, d) = (W, D)` pour une rotation de 0 ou 180 et `(D, W)` pour 90 ou 270. Une brique fait 3 plaques de haut, `plate2x4` une seule. L'ordre du tableau `bricks` est l'ordre de montage.

## Refaire une construction

La page d'une construction affiche la commande à lancer depuis le dossier de l'appli :

```sh
./build/bin/brick --rebuild http://<hôte>/api/builds/<id>
```
