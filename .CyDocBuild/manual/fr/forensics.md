---
id: forensics
title: Structure du fichier et outils manuels
description: Lire les octets d’origine et paramétrer une mesure forensique.
section: Espace de travail
parent: overview
order: 1
sourceRevision: 1
---

## Examiner la structure du fichier {#file-structure}

Ouvrez **Structure du fichier** et sélectionnez un bloc pour lire son rôle, son adresse, sa taille et les champs décodés. L’explorateur affiche les octets en hexadécimal et en texte imprimable. Accédez à une adresse décimale ou hexadécimale, ou exportez un bloc ou la plage affichée. Pour un PNG, le CRC compare les octets du bloc à la somme de contrôle enregistrée. L’explorateur d’octets est aussi disponible en dehors des inspections structurées PNG, JPEG, WebP et GIF.

```image
{"id":"png-structure","src":"assets/png-structure.png","title":"Examiner un bloc texte PNG","alt":"CyImageLab affiche l’adresse, le CRC et les octets d’origine d’un bloc texte PNG dans un fichier de démonstration.","controls":"minimal"}
```

## Utiliser un outil manuel {#manual-tools}

Choisissez un outil dans le menu de gauche, réglez ses paramètres et lancez-le. Consultez les **Réglages** pour connaître les composants facultatifs nécessaires.

| Outil | Éléments à examiner |
| --- | --- |
| Écarts JPEG et balayage des qualités | Recherchez des différences entre zones à une ou plusieurs qualités de recompression. Les détails fins et les textures peuvent aussi produire des écarts marqués. |
| Comparaison pixel par pixel | Ouvrez une référence de mêmes dimensions pour comparer les pixels. Alignez les deux images avant d’interpréter un écart généralisé. |
| Bruit, blocs répétés et spectre fréquentiel | Examinez les variations spatiales, les blocs identiques sur la grille d’analyse ou les motifs périodiques. Le spectre utilise des coordonnées fréquentielles. |
| Plan de bits et extraction | Choisissez les canaux, les positions des bits et l’ordre de parcours. Un motif apparent constitue une piste. Les conversions peuvent modifier les octets extraits. |
| Statistiques GPU par tuile et analyseurs installés | Lancez l’analyse choisie avec les ressources configurées. Les outils GPU dépendent de la compilation, du pilote et du compilateur de shaders. |

Consultez le panneau d’interprétation de l’outil pendant la comparaison des cartes. Les cartes spatiales se superposent à la frame décodée. Le spectre fréquentiel se compare visuellement et ses positions représentent des fréquences.
