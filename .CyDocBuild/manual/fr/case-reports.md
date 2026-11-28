---
id: case-reports
title: Conserver une enquête et exporter les rapports
description: Enregistrer les notes des pièces, comprendre le journal et choisir entre enquête, HTML et JSON.
section: Espace de travail
parent: overview
order: 3
previous: investigation#examination-filters
next: vision#send-a-preview
sourceRevision: 1
---

## Enregistrer une enquête {#case-file}

Ouvrez **Dossier d’enquête** (Ctrl+5). Chaque image ouverte devient une pièce identifiée par son SHA-256. Ajoutez des notes pour la pièce choisie et pour l’enquête entière. Le journal horodaté consigne les ouvertures, analyses, outils et exports.

Enregistrez avec Ctrl+S pour créer un fichier `.cycase`. Après ce premier enregistrement, les modifications réécrivent automatiquement le dossier. Si un fichier déjà consigné est rouvert avec d’autres octets, CyImageLab signale et journalise l’écart. Conservez les fichiers images d’origine avec vos documents de travail ; un dossier d’enquête ne les remplace pas.

Une note utile identifie le fichier, la frame, la référence, l’analyseur et les réglages, la zone observée et les raisons de l’interprétation. Distinguez les observations des hypothèses pour permettre à une autre personne de relire le raisonnement.

## Choisir un export {#exports}

| Format | Utilisation | Création |
| --- | --- | --- |
| `.cycase` | Reprendre une enquête avec les notes des pièces et son journal. | Ctrl+S ; conserver les originaux référencés. |
| Rapport HTML | Partager un rapport lisible et autonome avec la fiche de la pièce, l’aperçu, les cartes, constats, champs, notes et journal. | Ctrl+Maj+E ; ouvrir dans un navigateur pour imprimer ou enregistrer en PDF. |
| Rapport JSON | Traiter les résultats structurés dans un autre outil. Il inclut la synthèse, les résultats et les dimensions des cartes. | Ctrl+E ; activer **Fichier → Inclure les valeurs des cartes dans les exports** pour conserver les valeurs numériques. |
| PNG traité | Conserver le résultat d’une chaîne de filtres d’examen en pleine résolution. | **Exporter l’image traitée (PNG)** dans [l’outil de filtres](doc:investigation#examination-filters). |
| Plage binaire | Examiner ailleurs les octets d’origine d’un bloc ou d’une sélection. | Exporter le `.bin` depuis [Structure du fichier](doc:forensics#file-structure). |

Ouvrez le fichier exporté et vérifiez l’identité de l’image et les résultats utiles avant de le partager. Le rapport HTML peut contenir les aperçus des sources et des notes personnelles ; choisissez les éléments que vous souhaitez transmettre. Un export JSON sans valeurs de carte conserve les dimensions, mais celles-ci ne permettent pas de retrouver les valeurs numériques des cellules.
