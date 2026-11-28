---
id: forensics
title: Structure du fichier et outils manuels
description: Lire les octets d’origine et paramétrer une mesure forensique.
section: Espace de travail
parent: overview
order: 1
previous: overview#read-the-summary
next: investigation#compare-reference
kind: guide
sourceRevision: 2
---

## Examiner la structure du fichier {#file-structure}

Ouvrez **Structure du fichier** (Ctrl+3) et sélectionnez un bloc pour lire son rôle, son adresse, sa taille et les champs décodés. L’explorateur surligne ce bloc dans le fichier d’origine et affiche l’hexadécimal et le texte imprimable avec des adresses absolues. Saisissez une adresse décimale ou préfixée par `0x`, puis choisissez **Aller**. Exportez un bloc, la plage affichée ou une sélection d’octets en `.bin`.

Par exemple, ouvrez un PNG et sélectionnez un bloc texte. Comparez les champs décodés aux octets d’origine, puis examinez son CRC. Un CRC concordant vérifie la cohérence avec la somme enregistrée ; il n’établit pas l’auteur du fichier. L’explorateur d’octets reste disponible en dehors des inspections structurées PNG, JPEG, WebP et GIF.

```image
{"id":"png-structure","src":"assets/png-structure.png","title":"Examiner un bloc texte PNG","alt":"CyImageLab affiche l’adresse, le CRC et les octets d’origine d’un bloc texte PNG dans un fichier de démonstration.","controls":"minimal"}
```

La capture de démonstration utilise une ancienne disposition de l’atelier. Les champs du bloc et les octets d’origine illustrent la même inspection ; utilisez **Structure du fichier** (Ctrl+3) dans la disposition actuelle.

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

## Choisir le prochain contrôle {#choose-check}

Partez de la question à résoudre. Sélectionnez un nœud du graphe pour lire son rôle et ouvrir sa documentation. La vue textuelle liste les mêmes nœuds et connexions. **Explorer le graphe** active le déplacement et le zoom ; Échap revient à la lecture.

```graph
{"id":"investigation-routes","title":"Choisir un parcours d’investigation","nodes":[{"id":"question","title":"Que faut-il vérifier ?","description":"Choisissez la prochaine mesure à partir d’une question concrète sur le fichier ou ses pixels.","x":0,"y":160,"outputs":[{"id":"next","label":"Contrôler","type":"exec"}]},{"id":"bytes","title":"Octets d’origine","description":"Lire les blocs, adresses, sommes de contrôle et données ajoutées au fichier source.","x":340,"y":0,"inputs":[{"id":"in","label":"Fichier","type":"exec"}],"link":"doc:forensics#file-structure"},{"id":"pixels","title":"Motifs des pixels","description":"Lancer une mesure manuelle et interpréter sa carte avec le contenu de l’image.","x":340,"y":120,"inputs":[{"id":"in","label":"Pixels","type":"exec"}],"link":"doc:forensics#manual-tools"},{"id":"reference","title":"Autre version","description":"Comparer une référence de mêmes dimensions avant d’interpréter une carte de différence.","x":340,"y":240,"inputs":[{"id":"in","label":"Référence","type":"exec"}],"link":"doc:investigation#compare-reference"},{"id":"models","title":"Signaux des modèles","description":"Configurer un modèle disponible et lire son rôle et ses limites.","x":340,"y":360,"inputs":[{"id":"in","label":"Modèle","type":"exec"}],"link":"doc:vision#local-models"}],"links":[{"from":["question","next"],"to":["bytes","in"]},{"from":["question","next"],"to":["pixels","in"]},{"from":["question","next"],"to":["reference","in"]},{"from":["question","next"],"to":["models","in"]}]}
```

## Lire les cartes et les positions {#maps}

Dans **Investigation**, choisissez le résultat et sa carte avant de passer en **Superposition**. La bande sous l’image indique le pixel survolé, la cellule de carte et sa valeur d’origine. Les cartes spatiales suivent la grille de pixels ou de tuiles de l’analyseur ; les tuiles de bord sont coupées aux dimensions de l’image. Un spectre représente des fréquences ; sa superposition sert donc de comparaison visuelle.

Sélectionner un constat surligne sa région lorsqu’elle existe ; les paires de blocs répétés sont reliées par un trait. Une plage d’octets concerne le fichier d’origine, tandis qu’un cadre ou un masque concerne la frame décodée. Pour deux versions, suivez le [tutoriel de comparaison](doc:investigation#compare-reference). Pour une carte absente ou inattendue, consultez le [dépannage](doc:troubleshooting#maps).
