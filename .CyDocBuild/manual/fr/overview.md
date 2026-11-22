---
id: overview
title: Premiers pas avec CyImageLab
description: Ouvrir une image, lancer une analyse forensique et exporter son rapport.
section: Espace de travail
order: 0
sourceRevision: 1
---

CyImageLab examine les fichiers images et leurs pixels. Son application Windows combine une synthèse, des outils individuels et une visionneuse pour les cartes et annotations.

## Ouvrir et analyser une image {#first-analysis}

1. Ouvrez `CyImageLab.exe` et choisissez **Ouvrir une image**, ou déposez un fichier dans la fenêtre.
2. Dans **Synthèse et rapport**, sélectionnez les analyses à lancer et choisissez **Analyser**.
3. Sélectionnez un résultat pour lire les constats, le diagnostic et les cartes disponibles. Utilisez **Image**, **Carte** ou **Superposition** pour examiner les zones dans leur contexte. L’opacité de la superposition est réglable.
4. Choisissez **Exporter le rapport** pour enregistrer le JSON. Activez **Exporter les valeurs des cartes** dans les paramètres si vous avez besoin des valeurs numériques en plus des dimensions.

Les **Réglages** indiquent quels composants sont disponibles et ce qu’il manque à chaque analyseur indisponible. Pour un fichier comprenant plusieurs frames, choisissez la frame dans **Affichage** avant de l’analyser.

## Lire la synthèse {#read-the-summary}

Examinez la provenance et la structure du fichier avant d’interpréter les signaux de pixels. Un manifeste C2PA valide peut établir ce que le signataire a déclaré. La confiance accordée au signataire figure dans un champ distinct. En l’absence de manifeste, la provenance reste indéterminée. Les scores des détecteurs, les écarts JPEG et les blocs répétés aident à choisir des zones à inspecter. Le codec, le redimensionnement et le contenu de l’image peuvent tous influer sur ces mesures.

- [Examiner le fichier et les pixels](doc:forensics#file-structure)
- [Décrire les images et localiser les objets](doc:vision#send-a-preview)
- [Intégrer la bibliothèque ou automatiser via MCP](doc:integration#library)
