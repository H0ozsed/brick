# Chantier v2 : un outil de travail pour le bâtiment

Spécification produit et technique, second avis indépendant. Rédigée le
6 décembre 2026 pour Kaskad, à partir du dépôt `brick` au commit `574419e`
et d'une recherche sur les outils que les professionnels utilisent
vraiment. Ce document est fait pour être suivi tel quel par une équipe de
deux personnes sur un à deux jours.

La thèse tient en une phrase : **la partie chantier doit cesser d'être un
jeu de briques qu'on compare à un plan, et devenir une petite maquette
numérique en mètres (murs, ouvertures, dalles, toiture, pièces) qu'on
dessine sur PC, qu'on visite à l'échelle 1:1 en casque, et sur laquelle on
pointe l'avancement et les réserves.** Les briques, la physique, le séisme,
les confettis et la grue sortent de ce mode. Un seul fichier JSON décrit le
bâtiment, et tout en découle : la 3D, le plan d'architecte en SVG, le
rapport de chantier et, plus tard, l'export IFC.

---

## 0. Ce que le code actuel impose (à lire avant tout)

Quelques faits du dépôt changent la conception. Ils ont été vérifiés dans
les sources épinglées.

1. **evan n'expose aucun réglage de caméra à l'application.** Sur PC, la
   caméra appartient au moteur (clic droit pour tourner, W/A/S/D/Q/E). Le
   `Workshop` s'en accommode en déplaçant le monde : une matrice `_board`
   place le plateau devant la caméra (`Workshop::placeBoard`). La v2 garde
   ce principe, généralisé : une matrice `_world` place le bâtiment par
   rapport à la caméra, et l'appli coupe la capture du moteur avec
   `evanEngine->setShouldCaptureViewportInput(false)` quand elle pilote
   elle-même la vue (orbite, plan, visite).
2. **Les vues sont uniquement en perspective** (`utility::graphic::ViewF`,
   `setPerspective`, pas d'orthographique). La vue en plan « ortho » se
   fait donc par une astuce exacte : on aplatit le bâtiment (hauteurs
   écrasées, murs coupés à 1,20 m comme sur un vrai plan) et on le regarde
   pile d'en haut. Un plan perpendiculaire à l'axe de visée n'a aucune
   déformation de perspective : le rendu est identique à une projection
   orthographique.
3. **Plans de coupe : near = 1,0 et far = 4000 unités** sur PC
   (`glfw/IDesktopPlatform.cpp`) comme en XR (`openxr/IXrPlatform.cpp`).
   Si une unité vaut un mètre, tout ce qui est à moins d'un mètre de l'œil
   disparaît : impossible de passer une porte. Sur PC, on choisit donc une
   échelle de rendu de **20 unités par mètre** (near à 5 cm, far à 200 m),
   portée par une seule constante `bim::UnitsPerMetre`. En XR, la position
   de la tête vient d'OpenXR en mètres et cette astuce ne marche pas :
   **il faut faire passer le near XR à 0,05 m** (réglage dans evan ou dans
   l'hôte Android). C'est le premier point bloquant de la visite en casque,
   à traiter en tout début de chantier.
4. **Le format de sommet porte une position, une normale, deux flottants de
   « flags » et une couleur.** Le shader `glsl/mesh.frag` lit déjà
   `flags.x > 0.5` pour « non éclairé » et `flags.y` pour la lueur des
   fantômes. La v2 étend ce canal en **code matériau** (section 4.2) : le
   shader dessine béton, parpaing, bois et ardoise de façon procédurale à
   partir de la position monde, sans texture.
5. **Règle d'architecture du dépôt :** le code de `src/` est compilé pour
   Android et ne connaît que guillaume ; evan reste dans les hôtes ; le
   JSON est lu par Python (bibliothèque standard), qui passe à C++ un texte
   ligne par ligne (c'est déjà ainsi pour les briques : `lines_to_build` et
   `build_to_lines` dans `scripts/app.py`). La v2 suit le même schéma : la
   maquette et sa géométrie vivent dans `src/bim/` en C++ pur, sans evan,
   et seul un petit adaptateur par hôte transforme `bim::Mesh` en objets
   evan.

---

## 1. Pour qui, pour quoi, et ce que font les autres

### 1.1 Les utilisateurs

| Qui | Ce qu'il veut | Ce qu'il fait dans l'outil | Où |
| --- | --- | --- | --- |
| **Particulier qui fait construire** (maître d'ouvrage) | Comprendre sa future maison avant de signer ou avant que les murs soient montés : volumes, sens des portes, vue depuis la cuisine, surfaces | Visite à 1:1, regarde, demande des changements, voit l'avancement | Casque, avec quelqu'un qui le guide |
| **Architecte, dessinateur, constructeur de maisons individuelles** | Saisir vite un plan coté, le montrer, le corriger devant le client | Dessine murs et ouvertures, change les matériaux, présente | PC, puis casque pour la présentation |
| **Conducteur de travaux** | Savoir où en est chaque lot, lister les défauts, produire un compte rendu | Pointe l'avancement par élément, crée des réserves, sort le rapport | PC au bureau, casque ou PC au bungalow |
| **Maçon, chef d'équipe** | Savoir ce qu'il doit monter, à quelles cotes, où sont les réservations | Consulte le plan coté, mesure au mètre ruban virtuel, voit ses réserves | PC ou tablette (web), rarement le casque |

Rappel du contexte français : au-delà de 150 m² de surface de plancher, le
recours à un architecte est obligatoire pour une maison individuelle. En
dessous, beaucoup de maisons sont dessinées par des constructeurs ou des
dessinateurs. C'est le cœur de cible réaliste de Kaskad : pas de concurrence
avec Revit ou Archicad, mais un outil de **présentation et de suivi** qui
lit un plan simple et le rend compréhensible.

### 1.2 Les trois usages qui comptent le plus

1. **Visiter le projet à l'échelle 1:1 avant les travaux.** C'est l'usage
   qui fait signer. Les études sur la revue de projet en réalité virtuelle
   observent que l'immersion aide surtout les personnes qui lisent mal les
   plans 2D ([Chalmers](https://research.chalmers.se/publication/539111/file/539111_Fulltext.pdf),
   [ISCTE](https://repositorio.iscte-iul.pt/bitstream/10071/21241/1/45_13.pdf)).
   Un changement de cloison décidé à ce stade coûte zéro euro ; le même
   changement après le placo coûte une journée d'équipe.
2. **Saisir un plan coté en dix minutes et obtenir une maquette fiable.**
   Murs avec épaisseur réelle, portes avec leur sens d'ouverture, fenêtres
   avec allège, pièces avec leur surface. Sans cela, la visite n'est qu'une
   démo : il faut que le constructeur puisse refaire la maison de son
   client lui-même.
3. **Suivre le chantier sur la maquette.** Avancement par lot sur les vrais
   éléments (le mur M12 est monté, la dalle du RDC est coulée), réserves
   épinglées sur un élément avec photo et responsable, puis un rapport
   imprimable pour la réunion de chantier ou les opérations préalables à la
   réception (OPR).

### 1.3 Ce que font les outils du marché

- **SketchUp** est la référence de la saisie rapide : on clique des points,
  les inférences (extrémité, milieu, sur l'axe rouge ou vert) guident le
  pointeur, et on tape une longueur au clavier puis Entrée pour une cote
  exacte, affichée dans la boîte « Measurements »
  ([aide SketchUp](https://help.sketchup.com/en/sketchup/introducing-drawing-basics-and-concepts)).
  Ce couple « inférences + saisie de la cote » est ce que la v2 doit copier.
- **Archicad** place un mur sur une ligne de référence (face extérieure,
  axe ou face intérieure, du mur ou de son noyau) et décrit les murs
  composites par couches
  ([aide Graphisoft](https://help.graphisoft.com/AC/26/INT/%5C_AC26_Help/040_ElementsVB/040_ElementsVB-7.htm)).
  La v2 reprend la ligne de référence et des couches simples.
- **Graphisoft BIMx** est l'outil de présentation client d'Archicad : une
  « hyper-maquette » qui relie plans 2D et 3D, se navigue comme un jeu et
  se partage par un lien web
  ([Graphisoft](https://graphisoft.com/solutions/BIMx)). C'est exactement
  le positionnement à viser, avec le casque en plus.
- **Arkio** dessine en VR, sur Quest et sur PC : ses portes et fenêtres
  paramétriques percent le mur hôte et s'adaptent à ses dimensions, et ses
  maquettes partent vers Revit ou SketchUp
  ([Road to VR](https://roadtovr.com/?p=170464),
  [AEC Magazine](https://aecmag.com/cad/arkio-3-0-vrs-second-act-starts-in-the-browser/)).
  Détail parlant : la version 3.0 a déplacé son espace de travail
  principal dans le navigateur, parce que peu de gens dessinent en casque.
  La v2 en tire la même leçon : **on conçoit sur PC, on visite et on
  annote en casque.**
- **The Wild** et **IrisVR Prospect** faisaient de la revue de maquettes
  Revit et SketchUp en VR ; Autodesk a racheté The Wild en 2022 et remplacé
  les deux par **Autodesk Workshop XR**, qui tourne sur Meta Quest et dans
  un navigateur, avec audio multi-utilisateur et gestion d'observations
  ([Autodesk](https://www.autodesk.com/products/workshop-xr/overview),
  [The Wild](https://thewild.com/teams/engineering)). Les avis demandaient
  justement de meilleurs outils de modélisation en VR
  ([G2](https://www.g2.com/products/the-wild/reviews)) : les revues VR
  pures ne permettent pas de corriger sur place.
- **Fieldwire** (Hilti) et **Dalux Field** sont les outils de terrain des
  petites entreprises : liste de réserves épinglées sur le plan, photo,
  statut, puis vérification avant clôture
  ([The Digital Project Manager](https://thedigitalprojectmanager.com/tools/fieldwire-review/),
  [Capterra](https://www.capterra.com/p/142801/Fieldwire/reviews/2491197/)).
  Dalux rattache réserves et contrôles directement aux éléments de la
  maquette ([Dalux](https://www.dalux.com/?p=236482)), PlanRadar fait de
  même ([PlanRadar](https://planradar.com/us/?p=159940)). Le reproche le
  plus fréquent fait à Fieldwire porte sur les exports de rapport, jugés
  pauvres : un bon rapport est donc un vrai argument.
- **Les visionneuses IFC et le format BCF.** Le standard ouvert de
  buildingSMART décrit un mur percé par une ouverture et rempli par une
  porte (`IfcWall`, `IfcOpeningElement`, `IfcDoor`, relations
  `IfcRelVoidsElement` et `IfcRelFillsElement`)
  ([IFC 4.3](https://ifc43-docs.standards.buildingsmart.org/IFC/RELEASE/IFC4x3/HTML/concepts/Object_Composition/Element_Voiding/Element_Openings/content.html)).
  Les observations s'échangent en BCF : une « topic » par problème, avec
  des points de vue et des composants désignés par leur `IfcGuid`
  ([BCF](https://github.com/BuildingSMART/BCF/blob/1d3ad49bced7f27135c5ce4ca6ac3591ad1057b8/Documentation/README.md)).
  La v2 donne dès maintenant un GUID IFC à chaque élément, pour que les
  réserves s'exportent plus tard en BCF sans rien casser.

**Conclusion de positionnement :** Kaskad ne vend pas un logiciel de
conception BIM. Il vend un « BIMx + Fieldwire en casque » pour la maison
individuelle et les petits bâtiments : saisie rapide, visite fiable,
suivi par élément, rapport propre. C'est crédible devant un particulier et
devant une PME de maçonnerie, et réalisable avec XIDER.

---

## 2. Liste des fonctions v2

Classement par rapport valeur sur effort. « J1 » et « J2 » indiquent le jour
visé pour une équipe de deux (A : moteur et géométrie, B : interface,
Python et rapport). Tout ce qui n'est pas en J1 ou J2 est hors périmètre.

### 2.0 Socle (J1 matin, indispensable)

| # | Fonction | Valeur | Effort |
| --- | --- | --- | --- |
| S1 | Format `kaskad-bim/1` (JSON) et lecture par Python, passage à C++ en texte ligne | ★★★ | S |
| S2 | Trois projets exemples convertis depuis `tools/archiplan.py` (maison, immeuble, hangar) en vrais mètres | ★★★ | S |
| S3 | Générateur de géométrie : mur avec ouvertures découpées, dalle, toiture deux pans, porte, fenêtre | ★★★ | M |
| S4 | Matériaux procéduraux dans `mesh.frag` (code matériau dans `flags.x`) | ★★★ | S |
| S5 | Matrice monde unique `_world`, échelle `bim::UnitsPerMetre = 20` | ★★★ | S |

### 2.1 Visite (J1 après-midi) : c'est elle qu'on montre au client

| # | Fonction | Valeur | Effort | Jour |
| --- | --- | --- | --- | --- |
| V1 | Marche à la première personne, œil à 1,60 m au-dessus du niveau du sol fini, vitesse 1,4 m/s | ★★★ | S | J1 |
| V2 | Collision avec les murs : cercle de 0,25 m contre segments 2D, glissement le long des murs ; les baies de porte laissent passer | ★★★ | S | J1 |
| V3 | Portes qui s'ouvrent quand on s'approche (rotation animée du vantail dans son vrai sens) | ★★★ | S | J1 |
| V4 | Lumière de jour : ciel dégradé, soleil fixe, ombre de contact au pied de la maison, occlusion par sommets | ★★ | S | J1 |
| V5 | Mode présentation client : interface masquée, points de vue enregistrés (« Entrée », « Séjour », « Chambre 1 ») qu'on enchaîne avec ← et → en fondu | ★★★ | S | J2 |
| V6 | XR : téléportation à l'arc, rotation par crans de 30°, déplacement continu désactivé par défaut (recommandations de Meta : [locomotion](https://developers.meta.com/horizon/design/locomotion-best-practices/), [confort](https://developers.meta.com/horizon/design/locomotion-comfort-usability/)) | ★★★ | M | J2 |
| V7 | Maquette sur table en XR (échelle 1:50) que l'on saisit et tourne, et bouton « Entrer » qui passe à 1:1 à l'endroit pointé | ★★ | M | J2 si temps |

### 2.2 Conception (J1-J2) : sur PC, à la manière de SketchUp

| # | Fonction | Valeur | Effort | Jour |
| --- | --- | --- | --- | --- |
| C1 | Outil **Mur** : clics successifs, mur chaîné, double-clic ou Échap pour finir, fermeture sur le premier point | ★★★ | M | J1 |
| C2 | **Accrochage** : grille de 5 cm, extrémités, milieux, faces et axes de murs, angles 0/45/90° (Maj verrouille l'axe), prolongements en pointillé | ★★★ | M | J1 |
| C3 | **Cote en direct** pendant le tracé, et **saisie au clavier** : on tape `4.35` puis Entrée, le segment fait 4,35 m | ★★★ | S | J1 |
| C4 | Épaisseur, hauteur, ligne de référence (extérieur, axe, intérieur) et type de mur choisis avant le tracé | ★★★ | S | J1 |
| C5 | **Portes et fenêtres** depuis une bibliothèque (section 2.5), posées sur un mur en survol, distance aux angles affichée, sens d'ouverture inversé par F (intérieur/extérieur) et G (côté des paumelles) | ★★★ | M | J2 |
| C6 | **Pièces** : clic dans un espace fermé, détection du contour, nom, surface en m² calculée et affichée | ★★★ | M | J2 |
| C7 | **Vue plan 2D** (touche 1) : murs coupés à 1,20 m avec pochage, arcs d'ouverture, fenêtres en trois traits, cotes, surfaces | ★★★ | M | J2 |
| C8 | Sélection, panneau Propriétés éditable, Suppr, annuler/rétablir (instantanés complets du modèle, 100 niveaux) | ★★★ | S | J1 |
| C9 | **Mètre ruban** (T) : deux clics, longueur affichée, reste à l'écran jusqu'à Échap | ★★ | S | J2 |
| C10 | **Dalle** automatique sous le contour extérieur, et dalle dessinée à la main | ★★ | S | J2 |
| C11 | **Toiture** : deux pans ou quatre pans sur le contour, pente en %, débord 0,40 m, ardoise ou tuile | ★★ | M | J2 |
| C12 | Matériaux par mur (béton, parpaing, brique, bois, enduit) et par face intérieure (plâtre peint) | ★★ | S | J2 |
| C13 | Calques : Structure, Cloisons, Menuiseries, Toiture, Cotes, Annotations, Réserves, avec œil afficher/masquer | ★★ | S | J2 |
| C14 | Niveaux (R+1) dans les données, édition d'un niveau à la fois, niveaux supérieurs masquables | ★ | M | après |

### 2.3 Chantier (J2) : avancement, réserves, rapport

| # | Fonction | Valeur | Effort | Jour |
| --- | --- | --- | --- | --- |
| H1 | Chaque élément porte un lot (02 Gros œuvre, 03 Charpente-couverture, 04 Menuiseries extérieures, 05 Plâtrerie-isolation…) et un statut : à faire, en cours, fait, contrôlé | ★★★ | S | J2 |
| H2 | Vue « Avancement » : à faire en fantôme Sable translucide (tramé), en cours Safran, fait en matériau réel, contrôlé avec un liseré Lagon ; barre d'avancement par lot | ★★★ | S | J2 |
| H3 | **Réserve** épinglée sur un élément et un point précis : titre, lot, gravité (bloquante, majeure, mineure), responsable, échéance, statut (ouverte, levée, vérifiée), photo facultative | ★★★ | M | J2 |
| H4 | Liste des réserves filtrable ; clic sur une ligne : la caméra va au point de vue enregistré | ★★ | S | J2 |
| H5 | **Rapport HTML imprimable** : cartouche, plan SVG généré depuis le même JSON avec les réserves numérotées dessus, avancement par lot, tableau des réserves, journal | ★★★ | M | J2 |
| H6 | Export BCF des réserves, export IFC de la maquette | ★★ | L | après |
| H7 | Comparaison de deux dates d'avancement | ★ | M | après |

### 2.4 Ce qu'on abandonne (ou qu'on garde hors du mode chantier)

- **Les briques comme unité de construction du chantier.** Un bâtiment se
  décrit en murs et en mètres, pas en tenons de 0,5 m. Le jeu de briques
  reste un mode à part, intact.
- **La physique Jolt, le test de séisme, les briques « non soutenues ».**
  Ils sont faux pour du béton armé et décrédibilisent l'outil devant un
  pro. La collision de la visite se fait en 2D, plus simple et plus sûre.
- **Confettis, poussière, grue animée, sons « matériaux » de pose, score.**
  Gardez un seul son discret de validation. Un outil de travail ne
  félicite pas.
- **La démo qui se construit toute seule (`BRICK_DEMO=chantier`)** :
  remplacée par le mode présentation, qui montre un vrai projet.
- **Murs courbes, escaliers paramétriques, menuiseries sur mesure,
  ombres portées en temps réel, multi-utilisateur** : hors périmètre v2.
- **Dessiner les murs en casque** : non. En casque, on visite, on mesure,
  on retourne une porte, on change un matériau, on pose une réserve.

### 2.5 Bibliothèque de menuiseries (valeurs françaises courantes)

| Code | Désignation | L × H (m) | Allège (m) | Remarque |
| --- | --- | --- | --- | --- |
| `PE90` | Porte d'entrée | 0,90 × 2,15 | 0 | vantail 4 cm, seuil alu |
| `PI83` | Porte intérieure | 0,83 × 2,04 | 0 | passage utile ≈ 0,77 |
| `PI93` | Porte intérieure PMR | 0,93 × 2,04 | 0 | passage utile ≥ 0,83 |
| `PG` | Porte de garage sectionnelle | 2,40 × 2,00 | 0 | pas d'arc, tablier en 4 bandes |
| `F60` | Fenêtre 1 vantail | 0,60 × 0,75 | 1,30 | salle d'eau |
| `F120` | Fenêtre 2 vantaux | 1,20 × 1,35 | 0,90 | standard séjour, chambre |
| `PF` | Porte-fenêtre 2 vantaux | 1,40 × 2,15 | 0 | |
| `BV` | Baie coulissante | 2,40 × 2,15 | 0 | 2 vantaux coulissants |

Hauteur sous plafond par défaut 2,50 m. Mur extérieur par défaut : parpaing
20 cm, isolant 10 cm, plaque de plâtre 1,3 cm (31,3 cm au total, ligne de
référence sur la face extérieure). Cloison par défaut : 7 cm (plaque, ossature
48, plaque). Dalle 20 cm.

---

## 3. Le modèle de données « bim-lite »

### 3.1 Principes

- **Unités :** mètres, décimales en point, trois décimales au plus
  (précision au millimètre). Angles en degrés.
- **Repère du plan :** `x` vers la droite de la feuille, `y` vers le haut de
  la feuille (le nord par défaut, `north_deg` corrige). Dans le moteur,
  `monde.x = x`, `monde.z = -y`, `monde.y = altitude`. Ce passage se fait à
  un seul endroit, `bim::toWorld()`.
- **Identifiants :** chaque élément a un `id` court lisible (`M12`, `P3`,
  `F7`, `D1`, `T1`, `S4`, `R15`) et un `guid` IFC de 22 caractères, généré
  à la création et jamais modifié. Les réserves et l'avancement pointent
  vers l'`id`.
- **Une ouverture appartient à un segment de mur.** Sa position est une
  distance le long de ce segment, pas une coordonnée : déplacer le mur
  déplace la porte.
- **Le sens d'ouverture n'utilise jamais « gauche » ou « droite » seuls.**
  Les conventions varient d'un pays à l'autre, buildingSMART le dit
  lui-même ([IfcDoorTypeOperationEnum](https://ifc43-docs.standards.buildingsmart.org/IFC/RELEASE/IFC4x3/HTML/lexical/IfcDoorTypeOperationEnum.htm),
  [forum buildingSMART](https://forums.buildingsmart.org/t/door-swing-direction-confusion-ifcdoortypeoperationenum/1416)).
  On décrit deux choses géométriques :
  - `hinge` : `"start"` ou `"end"`, l'extrémité de la baie, côté départ ou
    côté arrivée du segment, où sont les paumelles ;
  - `swing` : `"left"` ou `"right"` **du segment orienté** (de `a` vers
    `b`), c'est-à-dire le côté vers lequel le vantail s'ouvre. Pour un mur
    extérieur tracé dans le sens trigonométrique, `"left"` est l'intérieur.
  L'interface traduit en langage courant (« s'ouvre vers le séjour,
  paumelles côté cuisine ») en regardant quelle pièce est de quel côté.

### 3.2 Le document

```json
{
  "format": "kaskad-bim/1",
  "project": {
    "name": "Maison Hoarau",
    "client": "M. et Mme Hoarau",
    "address": "Chemin des Lataniers, 97410 Saint-Pierre",
    "author": "Kaskad",
    "created": "2026-12-06T09:00:00Z",
    "north_deg": 0
  },
  "materials": [
    { "id": "parpaing", "label": "Parpaing creux 20", "code": "block",    "rgb": "#b9b4aa" },
    { "id": "beton",    "label": "Béton banché",      "code": "concrete", "rgb": "#a9a8a2" },
    { "id": "isolant",  "label": "Laine minérale",    "code": "insulation","rgb": "#e9d9a6" },
    { "id": "placo",    "label": "Plaque de plâtre",  "code": "plaster",  "rgb": "#f1eee8" },
    { "id": "enduit",   "label": "Enduit gratté",     "code": "render",   "rgb": "#ece6da" },
    { "id": "bois",     "label": "Chêne",             "code": "wood",     "rgb": "#b0814f" },
    { "id": "ardoise",  "label": "Ardoise naturelle", "code": "slate",    "rgb": "#4a5157" },
    { "id": "alu",      "label": "Aluminium RAL 7016","code": "metal",    "rgb": "#3b4146" },
    { "id": "vitrage",  "label": "Double vitrage",    "code": "glass",    "rgb": "#9fdad1" }
  ],
  "wall_types": [
    { "id": "ext-31", "label": "Mur extérieur parpaing 20 + doublage 10+1",
      "layers": [
        { "material": "enduit",   "thickness": 0.015 },
        { "material": "parpaing", "thickness": 0.200, "core": true },
        { "material": "isolant",  "thickness": 0.100 },
        { "material": "placo",    "thickness": 0.013 }
      ] },
    { "id": "cloison-7", "label": "Cloison 72/48",
      "layers": [
        { "material": "placo", "thickness": 0.013 },
        { "material": "isolant", "thickness": 0.046 },
        { "material": "placo", "thickness": 0.013 }
      ] }
  ],
  "levels": [
    { "id": "RDC", "name": "Rez-de-chaussée", "elevation": 0.00, "height": 2.70 },
    { "id": "R1",  "name": "Étage",           "elevation": 2.70, "height": 2.70 }
  ],
  "walls": [
    { "id": "M1", "guid": "2O2Fr$t4X7Zf8NOew3FLOH", "level": "RDC",
      "type": "ext-31", "height": 2.50, "base_offset": 0.00,
      "reference": "exterior",
      "points": [[0, 0], [12.0, 0], [12.0, 9.0], [0, 9.0]],
      "closed": true,
      "lot": "02", "status": "done" },
    { "id": "M2", "guid": "1hN0vZ3aD2xBy9Tq0WkXyp", "level": "RDC",
      "type": "cloison-7", "height": 2.50, "reference": "axis",
      "points": [[5.2, 0.313], [5.2, 8.687]], "closed": false,
      "lot": "05", "status": "todo" }
  ],
  "openings": [
    { "id": "P1", "guid": "0Lx2bQ...", "kind": "door", "catalog": "PE90",
      "wall": "M1", "segment": 0, "offset": 3.10,
      "width": 0.90, "height": 2.15, "sill": 0.00,
      "hinge": "start", "swing": "left",
      "frame_material": "alu", "leaf_material": "alu",
      "lot": "04", "status": "todo" },
    { "id": "F1", "guid": "3Kd...", "kind": "window", "catalog": "F120",
      "wall": "M1", "segment": 0, "offset": 7.20,
      "width": 1.20, "height": 1.35, "sill": 0.90,
      "leaves": 2, "frame_material": "alu",
      "lot": "04", "status": "todo" }
  ],
  "slabs": [
    { "id": "D1", "guid": "...", "level": "RDC", "kind": "floor",
      "thickness": 0.20, "top": 0.00, "material": "beton",
      "outline": [[0, 0], [12, 0], [12, 9], [0, 9]], "holes": [],
      "lot": "02", "status": "done" }
  ],
  "roofs": [
    { "id": "T1", "guid": "...", "level": "RDC", "kind": "gable",
      "outline_from": "M1", "ridge_axis": "x", "pitch_pct": 70,
      "overhang": 0.40, "eave_height": 2.70, "thickness": 0.25,
      "material": "ardoise", "lot": "03", "status": "todo" }
  ],
  "rooms": [
    { "id": "S1", "guid": "...", "level": "RDC", "name": "Séjour",
      "seed": [2.5, 4.5], "floor_material": "bois" }
  ],
  "viewpoints": [
    { "id": "V1", "name": "Entrée", "level": "RDC",
      "position": [3.55, -1.5], "yaw_deg": 0, "pitch_deg": -5 }
  ],
  "progress": {
    "lots": [
      { "code": "02", "name": "Gros œuvre" },
      { "code": "03", "name": "Charpente, couverture" },
      { "code": "04", "name": "Menuiseries extérieures" },
      { "code": "05", "name": "Plâtrerie, isolation" }
    ],
    "log": [
      { "date": "2026-12-04", "element": "M1", "from": "doing", "to": "done",
        "by": "J. Payet" }
    ]
  },
  "reserves": [
    { "id": "R1", "element": "F1", "point": [7.80, -0.10, 1.40],
      "title": "Appui de fenêtre fissuré", "lot": "04",
      "severity": "major", "assignee": "Menuiserie Grondin",
      "due": "2026-12-20", "status": "open",
      "created": "2026-12-06", "photo": "photos/R1.jpg",
      "viewpoint": { "position": [7.8, -2.0], "yaw_deg": 0, "pitch_deg": -10 } }
  ]
}
```

Notes sur les champs :

- **Murs.** `points` est la polyligne de la **ligne de référence** ;
  `reference` dit où elle se trouve (`exterior` : la face hors du polygone
  pour un mur fermé, quel que soit le sens de tracé, déterminé par le
  signe de l'aire ; pour un mur ouvert, la face gauche du segment
  orienté ; `axis` ; `interior`). Python normalise à l'enregistrement les
  contours fermés dans le sens trigonométrique, pour que `swing: "left"`
  veuille toujours dire « vers l'intérieur » sur un mur extérieur. L'épaisseur est la somme des couches du type. Une
  polyligne fermée (`closed`) a des angles à onglet (intersection des
  faces décalées) à chaque sommet. Une cloison qui touche un mur s'arrête
  sur sa face : l'accrochage « sur face » met le point exactement là, et
  le générateur n'a pas besoin de booléens.
- **Ouvertures.** `segment` est l'index du segment dans la polyligne,
  `offset` la distance entre le début du segment et le **bord** de la baie
  côté départ (pas son centre : c'est ce que le maçon mesure). `height`
  est la hauteur de baie, `sill` la hauteur d'allège depuis le sol fini du
  niveau. `kind` vaut `door`, `window`, `french_window`, `sliding`,
  `garage` ou `void` (trémie sans menuiserie).
- **Pièces.** Seul un point intérieur (`seed`) est stocké ; le contour se
  recalcule à chaque modification à partir des faces intérieures des murs.
  La surface affichée est donc toujours juste. On calcule une surface au
  sol nette (aire du contour, formule du lacet) ; la surface habitable
  légale déduit en plus les parties sous 1,80 m, hors périmètre v2.
- **Statuts.** `todo`, `doing`, `done`, `checked`. Le journal garde chaque
  changement avec la date et l'auteur.
- **Réserves.** `severity` vaut `blocking`, `major` ou `minor` ; `status`
  vaut `open`, `lifted` (levée par l'entreprise) ou `verified` (vérifiée
  par le maître d'œuvre), comme dans Fieldwire où une réserve est vérifiée
  avant d'être close.

### 3.3 Le passage à C++ : texte ligne par ligne

Comme pour les briques, Python lit et écrit le JSON (`scripts/bim.py`) et
échange avec C++ un texte simple dans un nouveau champ
`app::scripting::BimBridge::model`. Une ligne par objet, des champs séparés
par des espaces, les textes libres en fin de ligne après ` | ` :

```
#kaskad-bim/1
LEVEL RDC 0.00 2.70 | Rez-de-chaussée
WTYPE ext-31 render:0.015 block*:0.200 insulation:0.100 plaster:0.013
WALL M1 RDC ext-31 2.50 0.00 exterior closed 02 done 0,0 12,0 12,9 0,9
OPEN P1 door M1 0 3.10 0.90 2.15 0.00 start left PE90 04 todo
SLAB D1 RDC floor 0.20 0.00 concrete 02 done 0,0 12,0 12,9 0,9
ROOF T1 RDC gable M1 x 70 0.40 2.70 0.25 slate 03 todo
ROOM S1 RDC 2.5 4.5 wood | Séjour
VIEW V1 RDC 3.55 -1.5 0 -5 | Entrée
RES R1 F1 7.80 -0.10 1.40 04 major open | Appui de fenêtre fissuré
```

C++ n'a besoin que de `std::istringstream`. Les champs que C++ ignore (GUID,
photo, adresse) restent dans le JSON et Python les remet à l'écriture en
fusionnant par `id`. Aucune dépendance JSON n'entre dans le code C++.

### 3.4 Vers l'IFC (plus tard, en Python pur)

Un fichier IFC est du texte STEP : on peut l'écrire avec la bibliothèque
standard, sans IfcOpenShell. Le GUID IFC se fabrique à partir de
`uuid.uuid4()` encodé en base 64 sur 22 caractères (alphabet IFC).
Correspondances, en IFC4 :

| bim-lite | IFC |
| --- | --- |
| projet | `IfcProject` → `IfcSite` → `IfcBuilding` (`IfcRelAggregates`) |
| `levels[]` | `IfcBuildingStorey` (`Elevation`) |
| contenu d'un niveau | `IfcRelContainedInSpatialStructure` |
| `walls[]`, un objet par segment | `IfcWall` (`PredefinedType` `STANDARD` ou `PARTITIONING`), axe en `IfcPolyline`, corps en `IfcExtrudedAreaSolid` |
| `wall_types[].layers` | `IfcMaterialLayerSet` + `IfcMaterialLayerSetUsage` (`DirectionSense`, `OffsetFromReferenceLine` selon `reference`) |
| `openings[]` | `IfcOpeningElement` lié au mur par `IfcRelVoidsElement` |
| `kind: door` | `IfcDoor` lié à l'ouverture par `IfcRelFillsElement` ; `IfcDoorType` avec `OperationType` `SINGLE_SWING_LEFT` ou `SINGLE_SWING_RIGHT` calculé depuis `hinge` et `swing` ; `OverallWidth`, `OverallHeight` |
| `kind: window` | `IfcWindow` + `IfcWindowType` (`PartitioningType` `SINGLE_PANEL` ou `DOUBLE_PANEL_VERTICAL`) |
| `slabs[]` | `IfcSlab` (`FLOOR` ou `BASESLAB`) |
| `roofs[]` | `IfcRoof` (`GABLE_ROOF`, `HIP_ROOF`) qui agrège des `IfcSlab` `ROOF` |
| `rooms[]` | `IfcSpace` avec `Qto_SpaceBaseQuantities.NetFloorArea` |
| `materials[]` | `IfcMaterial` |
| lot, statut | jeu de propriétés `Pset_Kaskad_Chantier` (`Lot`, `Statut`, `DateStatut`) |
| `reserves[]` | pas dans l'IFC : un fichier BCF à côté, une topic par réserve, composant désigné par le `guid` de l'élément |

Sources : chaîne mur-ouverture-porte dans la documentation IFC 4.3
([Element Openings](https://ifc43-docs.standards.buildingsmart.org/IFC/RELEASE/IFC4x3/HTML/concepts/Object_Composition/Element_Voiding/Element_Openings/content.html),
[IfcRelFillsElement](https://ifc43-docs.standards.buildingsmart.org/IFC/RELEASE/IFC4x3/HTML/lexical/IfcRelFillsElement.htm),
[IfcDoor](https://ifc43-docs.standards.buildingsmart.org/IFC/RELEASE/IFC4x3/HTML/lexical/IfcDoor.htm)).
Pour `SINGLE_SWING_LEFT`, IFC place les paumelles à gauche vu dans le sens
de l'axe y positif de la porte, et le côté d'ouverture (tirant ou poussant)
se déduit de la position de la porte. Écrire un test qui exporte la maison
exemple et l'ouvre dans une visionneuse libre (BIMcollab Zoom, ou
`ifc-lite` dans le navigateur) avant de promettre l'IFC à un client.

---

## 4. Rendu, caméras, interface et commandes

### 4.1 Générer la géométrie (tout en `bim::Mesh`, sans evan)

```cpp
namespace bim {
	struct Vertex { glm::vec3 position, normal; glm::vec2 flags; std::uint32_t rgb; };
	struct Mesh   { std::vector<Vertex> vertices; std::vector<std::uint32_t> indices; };
}
```

L'adaptateur de l'hôte convertit `bim::Mesh` en `VertexF` d'evan et appelle
`addMesh(…, "default_material", "mesh")`. On reprend les fonctions `quad`
et `box` du `MeshBuilder` actuel de `Workshop.cpp` en les déplaçant dans
`src/bim/MeshBuilder.{hpp,cpp}`.

**Un objet evan par élément** (mur, vantail, fenêtre, dalle, pan de toit,
réserve) : la sélection, la mise en évidence et l'animation des portes
reviennent à changer une transformation ou à reconstruire un seul objet.
Une maison compte environ 150 objets : aucun souci.

**Mur avec ouvertures, sans booléens.** Pour un segment de longueur `L`,
on trie les ouvertures par `offset` et on découpe l'intervalle `[0, L]` en
morceaux :

1. entre deux ouvertures : un pan pleine hauteur ;
2. sous une fenêtre : l'allège, de 0 à `sill` ;
3. au-dessus d'une baie : le linteau, de `sill + height` à la hauteur du mur ;
4. dans la baie : les quatre **tableaux** (faces de l'épaisseur du mur :
   deux côtés, l'appui, la sous-face du linteau), éclairés comme des faces
   intérieures.

Chaque morceau est une boîte dont les faces gauche et droite prennent le
matériau de la couche extérieure (enduit) et de la couche intérieure
(plâtre). La face supérieure, visible en vue plan, est **découpée en bandes
par couche** : parpaing, isolant, plâtre. C'est ce qui donne un plan
crédible devant un architecte. Aux sommets d'une polyligne fermée, les
faces se rejoignent en onglet : on décale chaque segment de ses
demi-épaisseurs gauche et droite et on intersecte les droites décalées
des segments voisins.

**Porte.**
- Huisserie : trois boîtes de 4,5 × 7 cm (deux montants, une traverse),
  matériau du cadre.
- Vantail : boîte de 4 cm, largeur `width − 0,07`, hauteur `height − 0,03`,
  objet séparé dont le pivot est sur l'axe des paumelles. Une poignée : deux
  petites boîtes en métal, à 1,05 m du sol, côté opposé aux paumelles.
- Ouverture : angle de 0° (fermé) à 90°, du côté `swing`. En visite, la
  porte s'ouvre en 0,6 s quand la caméra est à moins de 1,5 m, se referme
  à plus de 3 m ; on ne la ferme jamais sur la personne.
- Symbole au sol (vue plan et calque Annotations en 3D) : un quart de
  cercle de rayon égal à la largeur du vantail, en ruban de 1,5 cm
  (24 segments, deux triangles chacun), plus le vantail dessiné ouvert à
  90° en ruban de 3 cm. Couleur Basalte à 70 %. Posé à 5 mm au-dessus du
  sol fini pour éviter le scintillement.

**Fenêtre.**
- Dormant : cadre de 6 × 7 cm sur le pourtour de la baie, au tiers
  extérieur de l'épaisseur du mur (là où on pose réellement une menuiserie
  en applique ou en tunnel). Ouvrants : un cadre de 5 cm par vantail, et le
  meneau central pour deux vantaux.
- Vitrage : un quad par vantail avec le code matériau `glass` (tramé, voir
  plus bas). Appui extérieur : boîte de 3 cm qui déborde de 4 cm, en béton.
  Tablette intérieure : 2 cm, en bois ou en plâtre.
- En plan : trois traits parallèles (deux faces du mur, le vitrage au
  milieu), plus la ligne de l'appui.

**Dalle.** Contour triangulé par oreilles successives (polygones simples,
trous reliés au contour par un pont), extrudé de son épaisseur. Faces du
dessus avec un anneau intérieur décalé de 30 cm pour l'occlusion
(ci-dessous).

**Toiture.** Deux pans : à partir du rectangle englobant du contour et de
`ridge_axis`, deux quads inclinés plus les deux pignons (triangles de
maçonnerie). Quatre pans : deux trapèzes et deux triangles. Épaisseur en
doublant chaque pan, rive et égout fermés par des bandes. Débord appliqué
sur les quatre côtés.

**Texte en 3D (cotes, surfaces, noms de pièces, numéros de réserves).**
Il n'y a pas de texte dans evan. On ajoute une **police à traits** dans
`src/bim/StrokeFont.{hpp,cpp}` : chiffres, lettres majuscules et
minuscules sans accents, `, . - ² m`, et les accents courants. Chaque
glyphe est une liste de segments sur une grille 4 × 6 ; chaque segment
devient un ruban de deux triangles. Environ 300 lignes de données, lisible
en XR comme sur PC, et la même fonction sert aux cotes en direct, aux
étiquettes de pièces (« Séjour 32,4 m² ») et aux numéros de réserves.

### 4.2 Faire « vrai » avec des triangles colorés

**Matériaux procéduraux dans le shader.** C'est le levier principal.
`flags.x` porte un code matériau, `flags.y` reste la lueur. Le shader
calcule un motif à partir de la position monde (en mètres, donc divisée
par `UnitsPerMetre`) et de la normale de face, choisit le plan de
projection selon l'axe dominant de la normale (projection triplanaire
simple), et module la couleur de sommet :

| Code (`flags.x`) | Matériau | Motif |
| --- | --- | --- |
| 0 | uni éclairé | rien (comportement actuel) |
| 1 | non éclairé | ciel, rubans de plan, texte (comportement actuel) |
| 2 | béton | bruit de valeur très doux (±3 %) à 0,4 m, plus les trous de banche tous les 1,20 × 0,60 m |
| 3 | parpaing | joints de 1 cm assombris de 25 % sur un appareil de 0,50 × 0,20 m décalé d'un demi-bloc ; variation ±4 % par bloc |
| 4 | brique | idem en 0,22 × 0,065 m, joints clairs |
| 5 | bois | lames de 0,14 m, variation ±6 % par lame, veinage en sinus étiré le long de la lame |
| 6 | ardoise | rangs de 0,20 m, ardoises de 0,25 m décalées, bas de rang assombri |
| 7 | verre | tramage 2 × 2 (`discard` un pixel sur deux) et teinte Lagon pâle : on voit à travers dans un rendu opaque |
| 8 | enduit, plâtre | grain très fin (±1,5 %) |
| 9 | fantôme (avancement « à faire ») | tramage un pixel sur quatre, teinte Sable |
| 10 | sol extérieur | herbe rase : bruit à deux échelles en vert-gris désaturé |

Exemple pour le parpaing :

```glsl
float hash(vec2 p) { return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453); }

vec3 blockPattern(vec3 base, vec2 uv)   // uv en mètres, sur la face
{
    float row  = floor(uv.y / 0.20);
    float x    = uv.x / 0.50 + 0.5 * mod(row, 2.0);
    vec2 cell  = vec2(floor(x), row);
    vec2 f     = vec2(fract(x) * 0.50, fract(uv.y / 0.20) * 0.20);
    float joint = step(f.x, 0.01) + step(f.y, 0.01);
    float tint  = 0.96 + 0.08 * hash(cell);
    return base * tint * (joint > 0.0 ? 0.75 : 1.0);
}
```

Le code se lit avec `int code = int(fragFlags.x + 0.5);`, et le test
existant `fragFlags.x > 0.5` devient `code == 1`. Attention à la
compatibilité : le jeu de briques écrit 0 ou 1, donc rien ne change pour
lui.

**Contours d'architecte.** Le mode « Maquette » (par défaut en conception)
montre des murs presque blancs (Papier) avec des arêtes sombres, comme
SketchUp. Sans géométrie de lignes, on génère les arêtes **depuis les
données** : chaque arête vive connue (haut des murs, angles verticaux,
contours des baies, rives de toit) devient une boîte de 12 mm de section
en Basalte, dans le même objet que l'élément. On ne cherche pas à
détecter les arêtes dans le shader. En mode « Matériaux » (visite), les
arêtes passent à 6 mm et 25 % d'opacité visuelle (couleur mélangée au
matériau), ou disparaissent.

**Occlusion ambiante par sommets.** Le rendu actuel interpole la couleur
des sommets : il suffit de découper les faces là où l'ombre doit
apparaître et d'assombrir les sommets concernés.
- Murs : faces découpées à 0,30 m du sol et à 0,20 m du plafond ; sommets
  du bas × 0,72, sommets du haut × 0,88. On voit immédiatement la plinthe
  « posée » au sol.
- Angles rentrants : découpe verticale à 0,25 m de chaque angle, sommets
  dans l'angle × 0,85.
- Dalles : anneau décalé de 0,30 m vers l'intérieur du contour de chaque
  pièce ; bord × 0,80, anneau × 1,0.
- Bâtiment sur le terrain : une couronne de 1,5 m autour de l'emprise,
  bord intérieur × 0,55, bord extérieur à la couleur du sol. C'est l'ombre
  de contact qui pose la maison sur son terrain.
- Tableaux des baies : × 0,90.

**Lumière.** Garder l'éclairage hémisphérique actuel de `mesh.frag`, mais
retirer le reflet spéculaire « plastique brillant » (`pow(…, 90.0) * 0.3`)
pour tous les matériaux sauf `metal` et `glass`, et le liseré de bord
(`rim`). Ce sont eux qui donnent l'aspect jouet. Soleil à 35° de hauteur,
venant du sud-ouest, blanc chaud `(1.0, 0.95, 0.86)`. Ciel : dôme non
éclairé, dégradé de `#d6efea` (Lagon très pâle) à l'horizon vers
`#9fdad1` au zénith, et sol à l'infini en `#e9e2d3`. Pas de soleil couchant
orange ni de ciel saturé.

**Sélection et survol.** Survol : arêtes de l'élément en Lagon `#4fb0aa`,
4 mm plus épaisses. Sélection : arêtes en Safran `#e4982b` et `flags.y`
à 0,05 (légère lueur). Jamais de recoloration du matériau.

### 4.3 Caméras

Toutes les caméras sont des matrices `_world` calculées par
`ArchitectCamera` et appliquées à chaque objet (`_engine.setObjectTransform(o, _world * local)`).
La caméra du moteur reste fixe pendant ces modes (capture coupée).

| Mode | Touche | Comportement |
| --- | --- | --- |
| **Plan** | 1 | Bâtiment aplati : murs coupés à 1,20 m, hauteurs écrasées à 2 cm, vu pile d'en haut. Molette : zoom vers le curseur. Clic milieu ou espace + glisser : déplacer. Pas de rotation (le nord reste en haut, sauf R qui tourne de 90°). Grille de 1 m (traits Lagon pâle) et de 5 m (plus marqués). |
| **Orbite** | 2 | Autour d'un pivot (centre du bâtiment, ou point cliqué avec double-clic milieu). Clic milieu + glisser : tourner. Maj + clic milieu : déplacer. Molette : zoom vers le curseur. Plongée limitée entre 5° et 89°. Option coupe horizontale (touche C) : murs coupés à 1,20 m en 3D, comme une maquette d'architecte ouverte. |
| **Visite** | 3 | Œil à 1,60 m du sol fini du niveau courant. Z/Q/S/D ou flèches (touches physiques W/A/S/D de GLFW, donc correct en AZERTY), souris pour regarder (clic droit maintenu), Maj pour marcher à 2,5 m/s. Collision 2D. Passage d'un niveau à l'autre par un point de vue. Champ de vision fixe, pas de balancement de tête. |
| **Présentation** | P | Visite sans interface ; ← et → parcourent les points de vue avec un fondu au Papier de 0,4 s (jamais de travelling, cela donne la nausée en casque) ; Échap quitte. |

Toutes les transitions entre modes se font en fondu de 0,3 s, pas en
mouvement de caméra animé.

**XR.** La tête vient d'OpenXR ; `_world` porte la position de l'utilisateur
dans le bâtiment (le « rig »). Hauteur des yeux : on garde la hauteur
réelle de la tête et on cale le sol virtuel sur le sol physique, ce qui
met naturellement la plupart des gens entre 1,55 et 1,75 m. Pour une
personne assise, un réglage « assis » ajoute la différence pour revenir
à 1,60 m.

### 4.4 Interface avec guillaume

Disposition sur PC (fenêtre 1600 × 900 de référence) :

```
┌──────────────────────────────────────────────────────────────────────────┐
│ KASKAD · Maison Hoarau · RDC ▾      Plan  3D  Visite      Conception │ Chantier │  ← barre haute 44 px
├────┬───────────────────────────────────────────────────────┬─────────────┤
│ ⌖  │                                                       │ PROPRIÉTÉS  │
│ ▭  │                                                       │ Mur M12     │
│ ⊓  │                 vue 3D / plan                         │ Type  ext-31│
│ ⊞  │                                                       │ Long. 4,350 │
│ ⌂  │                                                       │ Haut. 2,500 │
│ ▱  │                                                       │ Réf.  ext.  │
│ ⟷  │                                                       │ Lot   02    │
│    │                                                       │ Statut fait │
│ 56 │                                                       ├─────────────┤
│ px │                                                       │ CALQUES     │
│    │                                                       │ ◉ Structure │
│    │                                                       │ ◉ Cloisons  │
├────┴───────────────────────────────────────────────────────┴─────────────┤
│ Mur · cliquez le point suivant · Longueur [ 4,35 ] m · Accroche : extrémité │  ← barre d'état 32 px
└──────────────────────────────────────────────────────────────────────────┘
```

- **Barre d'outils verticale** à gauche, 56 px : Sélection (Espace), Mur
  (M), Ouverture (O), Pièce (R), Dalle (D), Toiture (K), Mètre (T). Icônes
  dessinées au trait de 1,5 px, une seule couleur, infobulle avec le
  raccourci. Pas d'émoji.
- **Panneau Propriétés** à droite, 280 px : champs texte éditables avec
  unité affichée, valeurs alignées à droite en chiffres tabulaires, trois
  décimales pour les mètres. Modifier un champ et appuyer sur Entrée
  reconstruit l'élément.
- **Calques** sous les propriétés : une ligne par calque, œil
  afficher/masquer, verrou.
- **Barre d'état** : consigne de l'outil en cours, champ de saisie de la
  cote (la « boîte de mesure » de SketchUp, qui reçoit les chiffres tapés
  au clavier sans clic préalable) et type d'accroche en cours.
- **Onglet Chantier** : la barre d'outils devient Pointer l'avancement (A),
  Réserve (N), Liste des réserves (L), Rapport (Ctrl+P) ; le panneau de
  droite affiche l'avancement par lot (barres fines) et la liste des
  réserves filtrable par lot, statut et gravité.
- **Bibliothèque de menuiseries** : un menu de guillaume ouvert par
  l'outil Ouverture, une ligne par code de la section 2.5 avec ses
  dimensions.
- Dialogues seulement pour les actions destructrices (supprimer un niveau,
  vider le projet) et pour la fiche de réserve.

**XR.** Un panneau guillaume flotte au-dessus de la main gauche, face à
l'utilisateur quand il tourne la paume vers lui (palette, comme dans
Arkio ou Gravity Sketch) : modes, calques, matériau de l'élément visé,
bouton Réserve. On le touche du doigt (poke) ou par pincement à distance.
Les fiches (réserve, propriétés) s'ouvrent à 0,6 m devant l'utilisateur,
à hauteur des yeux moins 15°, et suivent le regard avec retard
uniquement si on s'éloigne de plus de 1 m.

### 4.5 Commandes

**Clavier et souris (PC).**

| Action | Commande |
| --- | --- |
| Outils | Espace sélection, M mur, O ouverture, R pièce, D dalle, K toiture, T mètre |
| Vues | 1 plan, 2 orbite, 3 visite, P présentation, H vue d'ensemble, C coupe horizontale |
| Tracer | clic gauche : point ; double-clic ou Entrée sans valeur : terminer ; Échap : annuler le segment en cours ; Retour arrière : retirer le dernier point |
| Cote exacte | taper `4.35` ou `4,35` puis Entrée ; `4.35;90` donne aussi l'angle |
| Contraintes | Maj maintenue : verrouille la direction en cours ; Ctrl : désactive l'accrochage |
| Ouverture | survol d'un mur : prévisualisation ; F : sens d'ouverture (intérieur/extérieur) ; G : côté des paumelles ; Tab : catalogue suivant ; clic : poser |
| Édition | Suppr, Ctrl+Z, Ctrl+Y (et Ctrl+Maj+Z), Ctrl+D dupliquer, flèches : déplacer de 1 cm (Maj : 10 cm) |
| Fichier | Ctrl+S enregistrer, Ctrl+O ouvrir, Ctrl+P rapport, Ctrl+E export (plus tard IFC) |
| Navigation | clic milieu glisser : orbite (plan : déplacer) ; Maj + milieu : déplacer ; molette : zoom au curseur ; clic droit maintenu : regarder (visite) |
| Chantier | A : statut suivant de l'élément visé ; N : nouvelle réserve au point visé ; L : liste |

**Manettes Meta Quest.**

| Commande | Main droite | Main gauche |
| --- | --- | --- |
| Gâchette | sélectionner, valider, ouvrir une porte | sélectionner dans le panneau |
| Grip | saisir la maquette (mode 1:50) | saisir la maquette (deux mains : échelle et rotation) |
| Joystick | avant : arc de téléportation, relâcher pour aller ; gauche/droite : rotation de 30° (réglable 45°, 90°) | déplacement continu, désactivé par défaut, activable avec vignette |
| A / X | mètre ruban : deux pressions posent les extrémités | afficher ou masquer la palette |
| B / Y | annuler | basculer 1:1 et maquette 1:50 |
| Menu | | quitter le mode présentation |

**Mains (suivi des mains).** Pincement : sélectionner ou valider.
Pincement maintenu de la main droite et paume vers le bas : arc de
téléportation. Index sur un panneau : poke. Saisie à deux mains : maquette.
La téléportation n'accepte que des points sur un sol, à plus de 0,3 m d'un
mur, jamais à travers un mur.

---

## 5. Identité visuelle professionnelle

### 5.1 Palette et rôles

| Rôle | Couleur | Usage | À éviter |
| --- | --- | --- | --- |
| Texte, traits, pochage du plan | Basalte `#1c2a2e` | texte courant, arêtes, murs coupés en plan, icônes | grands aplats de fond |
| Action, sélection | Safran `#e4982b` | élément sélectionné, bouton principal, statut « en cours » | texte sur fond clair (contraste ≈ 2,2:1, illisible) ; plus de 5 % de l'écran |
| Information, survol | Lagon `#4fb0aa` | survol, statut « contrôlé », liens | texte sur Papier (contraste ≈ 2,6:1) |
| Repères secondaires | Lagon clair `#9fdad1` | ciel au zénith, accroche « milieu » | |
| Fonds légers | Lagon pâle `#d6efea` | grille du plan, ciel à l'horizon, ligne de tableau survolée | |
| Fond des panneaux | Papier `#fdfcf9` | panneaux, feuille du rapport, murs en mode maquette | |
| Fond de la vue | Sable `#f5efe4` | fond de la vue plan, sol, statut « à faire » | |
| Alerte (hors charte, nécessaire) | Terre cuite `#b5482f` | réserves bloquantes et majeures, suppression | décoration |

Texte sur Safran ou Lagon : toujours en Basalte. Le rouge n'existe pas dans
la charte Kaskad mais un outil de chantier en a besoin pour les réserves ;
une terre cuite désaturée reste dans la famille chaude de Safran et de
Sable.

Couleurs des accroches pendant le tracé : extrémité Safran, milieu Lagon,
sur face ou sur axe Basalte, et pour les directions, la convention de
SketchUp que les professionnels connaissent, en version sourde : axe x
`#c0503a`, axe y du plan `#4f8a3c`.

### 5.2 Typographie

- **Familjen Grotesk** (Google Fonts, licence OFL) pour toute l'interface,
  copiée dans `assets/fonts/`. Trois tailles seulement sur PC : 13 px
  (propriétés, tableaux), 15 px (texte courant), 20 px (titre du projet).
  Graisses 400 et 600. Chiffres tabulaires pour toutes les cotes et
  surfaces.
- **Police à traits** pour tout ce qui est dans la scène 3D : un seul
  corps, hauteur 0,18 m en plan à l'échelle du bâtiment, 0,12 m pour les
  cotes. Elle rappelle le lettrage normalisé des plans techniques, ce qui
  sert le propos.
- Format des nombres français : `4,35 m`, `32,4 m²`, espace insécable
  avant l'unité, et toujours l'unité.

### 5.3 Ne pas avoir l'air d'une interface générée par une IA

L'impression « générique » vient de choix par défaut répétés. Les règles :

1. **Pas de coins très arrondis.** Rayon de 4 px sur les boutons et
   champs, 6 px sur les panneaux, 0 sur la barre d'outils et la barre
   d'état. L'accueil actuel utilise 28 px de rayon : c'est le signe d'une
   appli grand public, pas d'un outil.
2. **Des filets, pas des ombres.** Séparations par un trait de 1 px en
   Basalte à 12 % ; aucune ombre portée, aucun flou, aucun verre dépoli,
   aucun dégradé dans l'interface.
3. **Densité d'outil professionnel.** Lignes de 28 px dans les panneaux,
   étiquettes à gauche, valeurs alignées à droite. Un outil de travail
   montre beaucoup d'informations calmes ; une interface de démonstration
   montre peu d'informations en gros.
4. **Le vocabulaire du métier, exact.** « Allège », « tableau »,
   « linteau », « huisserie », « lot 02 Gros œuvre », « réserve levée »,
   « OPR ». Jamais « Super ! », « Bravo », « Votre maison magique ».
5. **Un cartouche d'architecte** en bas à droite du plan et du rapport :
   projet, adresse, niveau, échelle, date, indice de révision, nord. C'est
   le détail que les pros reconnaissent immédiatement.
6. **Safran rare.** S'il y a plus d'un aplat Safran à l'écran en dehors de
   la sélection, c'est qu'il y en a trop.
7. **Pas d'icônes de remplissage, pas d'émoji, pas d'illustrations 3D
   brillantes.** Icônes au trait, dessinées pour l'appli (mur = deux
   traits parallèles, porte = arc, fenêtre = trois traits), cohérentes
   avec les symboles du plan.
8. **Le mouvement sert à comprendre.** Fondus de 0,3 s, porte qui s'ouvre,
   rien d'autre. Pas de rebond, pas d'apparition en cascade.
9. **Rapport sobre :** noir sur blanc, une couleur d'accent, tableaux
   lisibles à l'impression en niveaux de gris, numéros de réserves
   identiques sur le plan et dans le tableau.

---

## 6. Plan de réalisation

Les étapes sont dans l'ordre. Chaque étape finit par des vérifications
qu'on fait réellement avant de passer à la suivante. La commande de
référence pour une vérification sans intervention reste
`GETTING_STARTED_MAX_FRAMES=120 ./build/bin/getting_started …`, avec une
nouvelle option `--architecte <fichier.bim.json>`.

### Étape 0 : échelle et plans de coupe (A, 1 h)

- Ajouter `bim::UnitsPerMetre = 20.0f` dans `src/bim/Units.hpp` et
  `bim::toWorld(glm::vec2 plan, float altitude)`.
- Vérifier avec l'agent `library-scout` le réglage du plan proche en XR
  (`XrSwapchainContext.cpp` lit `view.getNearPlane()`) et le passer à
  0,05 m sur Android. Si evan ne le permet pas, ouvrir un ticket sur evan
  avec `report-issue` : sans cela, la visite en casque coupe les murs à un
  mètre de l'œil.

*Vérification :* sur PC, une boîte de 1 m posée à 0,3 m de la caméra
s'affiche en entier ; en casque, la main tendue à 30 cm d'un mur virtuel
voit le mur.

### Étape 1 : modèle et lecture (B, 2 h)

- `scripts/bim.py` : `load(path)`, `save(doc, path)`, `to_lines(doc)`,
  `merge_lines(doc, lines)`, `new_guid()` (IFC 22 caractères),
  `validate(doc)` (ouvertures dans leur segment, pas de chevauchement,
  allège + hauteur ≤ hauteur du mur).
- `web/examples/bim/maison.bim.json`, `immeuble.bim.json`,
  `hangar.bim.json` : convertis à la main depuis `SHEETS` de
  `tools/archiplan.py` (1 tenon = 0,5 m) puis corrigés aux vraies
  épaisseurs.
- `src/scripting/Services.hpp` : `struct BimBridge { std::string request,
  argument, model, message; }` à côté de `BrickBridge`, ajouté à
  `Services` ; liaison dans `src/scripting/Scripting.cpp` ; mise à jour de
  `tests/ScriptingTest.cpp` et `tests/scripts/fixture.py` (règle du dépôt).
- `src/bim/Model.hpp` : `Level`, `WallType`, `Layer`, `Wall`, `Opening`,
  `Slab`, `Roof`, `Room`, `Viewpoint`, `Reserve`, `Status`, `Model`.
- `src/bim/ModelText.{hpp,cpp}` : `Model parse(const std::string &lines,
  std::vector<std::string> &errors)` et `std::string write(const Model &)`.

*Vérifications :* `python3 -I -c "import scripts.bim as b; …"` fait
l'aller-retour JSON → lignes → JSON sans perte sur les trois exemples ;
nouveau test `tests/BimTest.cpp` : `write(parse(x)) == x` ; une ligne
erronée produit un message avec son numéro de ligne, sans plantage.

### Étape 2 : géométrie (A, 4 h)

- `src/bim/MeshBuilder.{hpp,cpp}` : `quad`, `box`, `ribbon` (segment 2D
  en bande), `arc`, repris de `Workshop.cpp`, avec le code matériau.
- `src/bim/WallGeometry.{hpp,cpp}` : décalage des faces, onglets, découpe
  par ouvertures, tableaux, bandes de couches sur le dessus, découpes
  d'occlusion, arêtes.
- `src/bim/OpeningGeometry.{hpp,cpp}` : huisserie, vantail (pivot
  renvoyé à part), dormant, ouvrants, vitrage, appui, symboles de plan.
- `src/bim/SlabGeometry.{hpp,cpp}` (triangulation par oreilles),
  `src/bim/RoofGeometry.{hpp,cpp}`, `src/bim/StrokeFont.{hpp,cpp}`.
- `src/bim/Rooms.{hpp,cpp}` : contour d'une pièce depuis son point
  intérieur (graphe des faces intérieures des murs, plus petit cycle qui
  contient le point), aire par la formule du lacet.

*Vérifications (`tests/BimTest.cpp`) :* un mur de 4 m × 2,5 m × 0,2 m avec
une fenêtre de 1,2 × 1,35 à 0,9 m a un volume de
`4 × 2,5 × 0,2 − 1,2 × 1,35 × 0,2` à 1e-4 près (volume calculé à partir
des triangles, ce qui vérifie aussi que le maillage est fermé) ; une pièce
de 5 × 4 m intérieure fait 20,00 m² ; aucun triangle dégénéré ; le
maillage de la maison exemple compte moins de 60 000 triangles.

### Étape 3 : shader (A, 2 h)

- `glsl/mesh.frag` : code matériau, motifs du tableau 4.2, suppression du
  spéculaire et du liseré pour les matériaux mats, verre et fantôme
  tramés. `glsl/mesh.vert` ne change pas.

*Vérifications :* le jeu de briques s'affiche exactement comme avant
(capture comparée à l'œil) ; un mur de parpaing de 5 m montre 10 blocs par
rang et des rangs décalés ; on voit le jardin à travers une fenêtre.

### Étape 4 : hôte PC, affichage et caméras (A, 4 h)

- `platforms/desktop/BimScene3D.{hpp,cpp}` : l'adaptateur evan. Garde la
  table `id d'élément → objets evan`, convertit `bim::Mesh`, reconstruit un
  élément à la demande, applique `_world`.
- `platforms/desktop/ArchitectCamera.{hpp,cpp}` : modes Plan, Orbite,
  Visite, Présentation ; calcul de `_world` ; collision 2D en visite ;
  rayon de visée (`getView().viewPointToRay` puis passage dans le repère
  du plan par l'inverse de `_world`).
- `platforms/desktop/Architect.{hpp,cpp}` : la classe qui remplace le mode
  chantier du `Workshop`. Reçoit les événements, tient le `bim::Model`,
  l'historique d'annulation (pile de copies du modèle), l'outil courant,
  et parle au `BimBridge`.
- `platforms/desktop/main.cpp` : option `--architecte <fichier>` et
  bouton de l'accueil ; `--chantier` ouvre désormais `Architect` sur
  l'exemple maison.

*Vérifications :* `--architecte web/examples/bim/maison.bim.json` affiche
la maison ; touche 1 : plan lisible avec pochage, arcs de portes du bon
côté (comparer avec `maison.plan.svg`) ; touche 3 : on entre par la porte
d'entrée, on ne traverse aucun mur, la porte s'ouvre vers l'intérieur ;
120 images sans erreur de validation Vulkan ; plus de 60 images par
seconde sur la machine de développement.

### Étape 5 : outils de conception (A et B, 6 h)

- `src/bim/Snap.{hpp,cpp}` : accroches (grille, extrémité, milieu, face,
  axe, prolongement, angle), priorité dans cet ordre avec une tolérance
  de 12 px convertie en mètres selon le zoom ; renvoie le point et le type
  d'accroche.
- `src/bim/Edit.{hpp,cpp}` : opérations pures sur `Model` (ajouter un mur,
  insérer une ouverture, déplacer un point, supprimer avec ses
  ouvertures) ; c'est là que se testent les règles, pas dans l'hôte.
- Dans `Architect` : `WallTool`, `OpeningTool`, `RoomTool`, `SlabTool`,
  `RoofTool`, `TapeTool`, `SelectTool` (une petite classe par outil
  derrière une interface `Tool { onMove, onClick, onKey, preview }`).
- `src/scenes/ArchitectScene.{hpp,cpp}` (guillaume, interface seule) :
  barre haute, barre d'outils, Propriétés, Calques, barre d'état. Elle lit
  et écrit un `ArchitectUiState` simple dans `app::Context` ; l'hôte
  applique. Ajout de la scène dans `src/Application.hpp`.

*Vérifications :* refaire la maison exemple de zéro en moins de dix
minutes (chronométrer une personne qui ne l'a pas codée) ; taper `4.35`
puis Entrée donne un segment de 4,350 m dans Propriétés ; une porte posée
à 0,10 m d'un angle est refusée avec un message (« trop près de l'angle :
il faut au moins 0,15 m pour l'huisserie ») ; F et G changent l'arc dans
le plan de façon visible ; Ctrl+Z annule exactement la dernière action,
100 fois de suite.

### Étape 6 : chantier et rapport (B, 4 h)

- `src/bim/Progress.{hpp,cpp}` : avancement par lot (pondéré par le
  volume pour le gros œuvre, par le nombre d'éléments pour les
  menuiseries), changement de statut avec entrée de journal.
- `Architect` : outils Pointer (A) et Réserve (N), épingle de réserve
  (cône Terre cuite + numéro en police à traits, toujours tourné vers la
  caméra), point de vue enregistré avec la réserve.
- `scripts/site_report.py` : nouveau `render_bim(doc)` ; le plan SVG est
  produit par `tools/archiplan.py` modifié pour lire un `.bim.json` (les
  `SHEETS` codés en dur disparaissent) et y dessiner les réserves
  numérotées.
- `web/static/chantier.html` : afficher le rapport et, si le temps le
  permet, une visionneuse three.js du même JSON pour le client sans casque.

*Vérifications :* marquer trois murs « fait » fait monter la barre du
lot 02 du bon pourcentage (calcul à la main) ; une réserve créée en visite
apparaît au même numéro sur le plan du rapport et dans le tableau ; le
rapport s'imprime sur deux pages A4 lisibles en niveaux de gris ;
recharger le fichier restitue réserves et statuts à l'identique.

### Étape 7 : XR (A, 4 h, J2 si l'étape 0 est réglée)

- Hôte Android : même adaptateur que `BimScene3D` (le code de géométrie
  est dans `src/bim/` et compile déjà pour Android), téléportation,
  rotation par crans, palette de main gauche, portes, réserve.

*Vérifications :* une visite de 10 minutes sans inconfort sur trois
personnes, dont une qui n'a jamais porté de casque ; 72 images par seconde
tenues dans la maison exemple ; impossible de se téléporter dans un mur
ou hors du terrain.

### Étape 8 : nettoyage (B, 1 h)

- Retirer du mode chantier du `Workshop` : plan en briques, séisme,
  démonstration automatique, grue, confettis. Le jeu de briques reste
  inchangé.
- `docs/` : une page `docs/chantier.md` sur le format `kaskad-bim/1` et les
  commandes. Lancer `./tools/run-clang-format.sh`, en-tête MIT sur chaque
  nouveau fichier, commentaires Doxygen sur les déclarations publiques,
  passage de l'agent `boundary-reviewer` (aucun evan dans `src/bim/`,
  aucun pybind11 hors de `Scripting.cpp`).

*Vérifications :* `ctest --preset default` passe ; la CI Linux, macOS,
Windows et Android est verte.

### Répartition sur deux jours

| | A (moteur, géométrie) | B (interface, Python, rapport) |
| --- | --- | --- |
| J1 matin | étape 0, début étape 2 (murs, ouvertures) | étape 1 |
| J1 après-midi | fin étape 2, étape 3, étape 4 | `ArchitectScene` (étape 5, partie interface) |
| J2 matin | étape 5 (outils Mur, Ouverture, accroches) | étape 6 (Progress, rapport, archiplan) |
| J2 après-midi | étape 7 si possible, sinon Pièce, Dalle, Toiture, Mètre | étape 5 (Propriétés, Calques), étape 8 |

Si une seule chose doit marcher à la fin du premier jour, c'est la visite
de la maison exemple, chargée depuis un vrai fichier en mètres, avec ses
portes du bon côté. C'est ce qu'on montre au particulier, et c'est ce qui
prouve au constructeur que la maquette est fiable.

---

## Sources

- SketchUp, notions de base du dessin et boîte de mesure : <https://help.sketchup.com/en/sketchup/introducing-drawing-basics-and-concepts>
- Graphisoft Archicad, ligne de référence des murs : <https://help.graphisoft.com/AC/26/INT/%5C_AC26_Help/040_ElementsVB/040_ElementsVB-7.htm>
- Graphisoft BIMx : <https://graphisoft.com/solutions/BIMx>
- Arkio : <https://roadtovr.com/?p=170464>, <https://aecmag.com/cad/arkio-3-0-vrs-second-act-starts-in-the-browser/>, <https://ribaj.com/products/arkio-virtual-reality-modelling-software>
- Autodesk Workshop XR (successeur de The Wild et IrisVR Prospect) : <https://www.autodesk.com/products/workshop-xr/overview>
- The Wild : <https://thewild.com/teams/engineering>, avis G2 : <https://www.g2.com/products/the-wild/reviews>, panorama AEC Magazine : <https://aecmag.com/vr-mr/12-tools-for-collaborative-vr-for-architecture/>
- Fieldwire : <https://thedigitalprojectmanager.com/tools/fieldwire-review/>, <https://www.capterra.com/p/142801/Fieldwire/reviews/2491197/>
- Dalux Field : <https://www.dalux.com/?p=236482> ; PlanRadar : <https://planradar.com/us/?p=159940>
- IFC 4.3, ouvertures et portes : <https://ifc43-docs.standards.buildingsmart.org/IFC/RELEASE/IFC4x3/HTML/concepts/Object_Composition/Element_Voiding/Element_Openings/content.html>, <https://ifc43-docs.standards.buildingsmart.org/IFC/RELEASE/IFC4x3/HTML/lexical/IfcDoorTypeOperationEnum.htm>, <https://ifc43-docs.standards.buildingsmart.org/IFC/RELEASE/IFC4x3/HTML/lexical/IfcRelFillsElement.htm>
- Ambiguïté gauche/droite des portes : <https://forums.buildingsmart.org/t/door-swing-direction-confusion-ifcdoortypeoperationenum/1416>
- BCF : <https://github.com/BuildingSMART/BCF/blob/1d3ad49bced7f27135c5ce4ca6ac3591ad1057b8/Documentation/README.md>
- Meta, locomotion et confort : <https://developers.meta.com/horizon/design/locomotion-best-practices/>, <https://developers.meta.com/horizon/design/locomotion-comfort-usability/>
- Réalité virtuelle et compréhension du projet par le client : <https://research.chalmers.se/publication/539111/file/539111_Fulltext.pdf>, <https://repositorio.iscte-iul.pt/bitstream/10071/21241/1/45_13.pdf>
