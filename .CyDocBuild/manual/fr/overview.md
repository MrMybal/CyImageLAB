---
id: overview
title: Premiers pas avec CyImageLab
description: Comprendre l’atelier, lancer une première analyse et choisir la suite de l’enquête.
section: Espace de travail
order: 0
previous:
next: forensics#file-structure
sourceRevision: 4
---

CyImageLab examine les octets d’origine, les pixels décodés et la provenance d’une image. L’atelier Windows/Linux réunit des analyses automatisées, des mesures individuelles et une visionneuse de cartes et d’annotations. Le moteur C++20 peut aussi être intégré dans une autre application ou utilisé via [MCP](doc:integration#mcp).

Prévoyez un fichier à examiner et un emplacement pour enregistrer le rapport. Les outils et modèles facultatifs ne sont requis que pour les analyses qui les utilisent. Au premier lancement, l’assistant de configuration indique les composants prêts ; il se rouvre depuis **Aide**. Conservez le dossier `Documentation` complet à côté des exécutables pour ouvrir ce manuel avec **Aide → Manuel utilisateur** ou **F1**.

Les paquets Linux ciblent Ubuntu 24.04 / glibc 2.39+ en x64. Installez les dépendances système indiquées dans le `README.fr.md` du paquet : SDL2, OpenGL, le chargeur Vulkan, Zenity, libcurl et les bibliothèques de l’environnement Python privé inclus. Le chargeur Vulkan est requis au démarrage ; les outils GPU demandent aussi un pilote Vulkan. Les copies portables conservent leurs réglages et leur cache sous `UserData`, à côté de l’outil de mise à jour intégré.

## Ouvrir et analyser une image {#first-analysis}

Objectif : examiner une image et conserver des constats à relire. Utilisez un fichier PNG ou JPEG de démonstration ; les mesures intégrées ne demandent aucun téléchargement de modèle.

```steps
{"items":[{"title":"Ouvrir l’original","body":"Démarrez `CyImageLab.exe` sous Windows ou `CyImageLab` sous Linux, choisissez **Ouvrir une image** (Ctrl+O) ou déposez un fichier dans la fenêtre. Pour un fichier à plusieurs frames, choisissez **Affichage → Frame** avant l’analyse.","result":"**Vue d’ensemble** affiche le fichier, ses dimensions et son SHA-256. Si les pixels ne se décodent pas, la structure du fichier peut rester consultable.","troubleshooting":"Consultez [une image sans aperçu](doc:troubleshooting#image-preview)."},{"title":"Lancer les analyses choisies","body":"Choisissez les tâches dans **Analyses**, puis **Analyser (F5)**. Ouvrez les **Réglages** (Ctrl+,) pour vérifier la disponibilité lorsqu’une tâche réclame un composant facultatif.","result":"La vue d’ensemble affiche l’état de l’analyse, l’origine et les points d’attention regroupés par analyseur.","troubleshooting":"Consultez [une analyse indisponible](doc:troubleshooting#unavailable-analysis)."},{"title":"Examiner un constat dans son contexte","body":"Cliquez sur un point d’attention ou ouvrez **Investigation** (Ctrl+2). Sélectionnez un résultat, lisez son interprétation et ses diagnostics, puis utilisez **Image**, **Carte** ou **Superposition**. Réglez l’opacité et examinez la valeur sous le pointeur.","result":"La carte choisie et les constats localisés apparaissent sur la frame décodée. L’inspecteur présente les constats et les champs."},{"title":"Conserver le résultat","body":"Exportez le JSON avec Ctrl+E, ou un **rapport HTML** illustré avec Ctrl+Maj+E. Enregistrez l’enquête en `.cycase` avec Ctrl+S pour garder les notes et son journal.","result":"Vous disposez d’un rapport à partager et, si vous l’avez enregistrée, d’une enquête à poursuivre. Consultez [les enquêtes et exports](doc:case-reports#exports) pour choisir le format adapté."}]}
```

```diagram
{"type":"flow","title":"Du fichier source au constat documenté","description":"Gardez le fichier source identifiable, examinez les mesures dans le contexte de l’image, puis enregistrez les observations et les rapports.","nodes":[{"id":"open","label":"Ouvrir l’original","x":10,"y":10},{"id":"analyze","label":"Lancer les analyses","x":270,"y":10},{"id":"inspect","label":"Examiner les constats","x":270,"y":150},{"id":"save","label":"Enregistrer notes et rapport","x":10,"y":150}],"edges":[{"from":"open","to":"analyze"},{"from":"analyze","to":"inspect"},{"from":"inspect","to":"save"}]}
```

## Se repérer dans l’atelier {#workspace}

| Page | Utilisation |
| --- | --- |
| **Vue d’ensemble** · Ctrl+1 | Identifier le fichier et lire l’origine et les points d’attention. |
| **Investigation** · Ctrl+2 | Choisir un résultat, comparer ses cartes et lire l’inspecteur. |
| **Structure du fichier** · Ctrl+3 | Examiner les blocs, sommes de contrôle et plages d’octets d’origine. |
| **Outils manuels** · Ctrl+4 | Lancer une mesure avec ses propres paramètres ou appliquer des filtres d’examen. |
| **Dossier d’enquête** · Ctrl+5 | Conserver les pièces, les notes et un journal horodaté. |

La visionneuse propose l’ajustement, le 1:1 et le zoom ; le bouton du milieu déplace la vue. **Comparer** propose le côte à côte, un rideau à déplacer et le clignotement. Suivez le [tutoriel de comparaison avec une référence](doc:investigation#compare-reference) pour reproduire la démarche.

## Lire la synthèse {#read-the-summary}

Examinez la provenance et la structure du fichier avant d’interpréter les signaux de pixels. Un manifeste C2PA valide peut établir ce que le signataire a déclaré. La confiance accordée au signataire figure dans un champ distinct. En l’absence de manifeste, la provenance reste indéterminée. Les scores des détecteurs, les écarts JPEG et les blocs répétés aident à choisir des zones à inspecter. Le codec, le redimensionnement et le contenu de l’image peuvent tous influer sur ces mesures.

Comparez les scores au sein d’un même analyseur. Les valeurs DDA et UnivFD sont des scores bruts ; elles ne constituent ni des probabilités calibrées ni un verdict. Une analyse indisponible ou en échec ne permet aucune conclusion sur l’image. Notez l’analyseur, les réglages, la zone observée et les autres explications possibles.

- [Examiner le fichier et les pixels](doc:forensics#file-structure)
- [Décrire les images et localiser les objets](doc:vision#send-a-preview)
- [Comparer des versions et appliquer des filtres d’examen](doc:investigation#compare-reference)
- [Conserver une enquête et exporter des rapports](doc:case-reports#case-file)
- [Résoudre un problème](doc:troubleshooting)
- [Intégrer la bibliothèque ou automatiser via MCP](doc:integration#library)
