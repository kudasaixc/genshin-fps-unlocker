# Produit : Genshin FPS Tray

## Promesse

Un utilitaire C++ natif, léger et transparent qui lance Genshin dans le bon ordre, déverrouille sa fréquence d'images, mesure le résultat réellement obtenu et explique clairement tout échec.

## User story principale

> En tant que joueur PC équipé d'un écran à haute fréquence, je veux lancer Genshin depuis un seul endroit avec un profil adapté à mon écran, afin d'obtenir une animation fluide sans devoir comprendre les adresses mémoire, les arguments Unity ou l'ordre de lancement.

Parcours cible :

1. Premier lancement : l'installation HoYoPlay est détectée automatiquement.
2. L'utilisateur choisit un profil (`Équilibré`, `Écran`, `Performance` ou personnalisé).
3. Un bouton ou le tray lance le jeu et acquiert le handle avant sa protection.
4. L'overlay confirme `FPS réels`, `limite`, `frametime` et état du déverrouillage.
5. Au prochain lancement, tout est automatique.

## Parité avec 34736384/genshin-fps-unlock

### Déjà présent

- déverrouillage FPS dynamique ;
- tray et persistance des réglages ;
- limites jusqu'à 480 FPS ;
- détection du jeu global/CN dans le registre HoYoPlay ;
- lancement du jeu depuis le tray dans le bon ordre ;
- lancement automatique ;
- fermeture automatique avec le jeu ;
- économie d'énergie à 10 FPS hors focus ;
- priorité normale, supérieure à la normale ou haute ;
- overlay FPS ;
- mode limite calée sur la fréquence de l'écran.

### Parité réalisée dans la v2

- valeur FPS personnalisée par saisie ;
- sélection ou remplacement manuel du chemin du jeu ;
- lancement fenêtré sans bordure, plein écran borderless ou exclusif ;
- résolution personnalisée et sélection du moniteur ;
- HDR Windows pour l'entrée registre du jeu ;
- arguments de lancement supplémentaires ;
- démarrage automatique avec Windows ;
- panneau de réglages et provenance de la build ;
- profils écran VRR, raccourcis globaux et overlay configurable ;
- FPS, 1% low, frametime et diagnostic local exportable ;
- packaging reproductible avec SHA-256.

### Fonctions volontairement isolées ou dépendantes d'une infrastructure

- vérification de mise à jour : à connecter quand le dépôt et son canal de release seront définis ;
- signature Authenticode : nécessite un certificat de signature de code ;
- UI mobile et chargement de DLL tierces : à maintenir dans un module avancé séparé, désactivé par défaut.

## Différenciation

### 1. Prouver que cela fonctionne

- état `En attente / Handle acquis / Signature validée / Actif` ;
- compteur FPS ETW intégré ;
- FPS moyen, 1% low et graphe de frametime sur 30 secondes ;
- diagnostic exportable ne contenant aucune donnée de compte ;
- après une mise à jour, aucune écriture tant que la signature et la page mémoire ne sont pas validées.

### 2. Profils intelligents par écran

- détection de la fréquence exacte et du VRR ;
- profils automatiques 60/120/144/165/240/360/480 Hz ;
- limite VRR recommandée configurable sous la fréquence maximale ;
- profil différent par moniteur et par alimentation secteur/batterie.

### 3. Fluidité plutôt que chiffre maximal

- alerte lorsque les FPS sont élevés mais le frametime instable ;
- comparaison A/B 60 FPS contre le profil choisi ;
- détection CPU/GPU-bound à partir des compteurs disponibles ;
- recommandation de cap stable au lieu de proposer systématiquement 480 FPS.

### 4. Confiance

- build reproductible et hash SHA-256 affiché ;
- exécutable signé lorsque la distribution commence ;
- page locale expliquant précisément les appels sensibles (`OpenProcess`, `ReadProcessMemory`, `WriteProcessMemory`) ;
- aucun téléchargement ou mise à jour silencieux ;
- pas de télémétrie par défaut ;
- mode avancé dangereux désactivé par défaut.

### 5. Expérience

- interface française/anglaise moderne mais optionnelle : le tray reste suffisant ;
- raccourcis pour changer de profil en jeu ;
- overlay personnalisable : coin, taille, opacité, couleur et métriques ;
- import/export des profils ;
- notification unique et actionnable, jamais de spam.

## Ordre de réalisation

1. Terminer la parité de lancement et l'écran de réglages.
2. Ajouter le graphe de frametime, les 1% low et les profils écran.
3. Construire le diagnostic de compatibilité et les builds reproductibles.
4. Ajouter les fonctions avancées isolées seulement après stabilisation du cœur.

## Positionnement

Le projet de référence est un « FPS unlocker ». Celui-ci doit devenir un **gestionnaire de fluidité pour Genshin** : il ne se contente pas d'écrire une valeur, il lance correctement, mesure, explique et recommande.
