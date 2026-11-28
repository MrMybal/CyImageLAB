---
id: investigation
title: Comparer les images et examiner les détails
description: Suivre deux tutoriels pour comparer une référence et révéler des détails avec les filtres d’examen.
section: Espace de travail
parent: forensics
order: 2
previous: forensics#maps
next: case-reports#case-file
sourceRevision: 1
---

## Comparer avec une référence {#compare-reference}

Objectif : localiser les différences entre deux versions d’une image. Préparez l’image à examiner et une référence de mêmes dimensions et alignement. Un recadrage, un redimensionnement ou un décalage peut produire des différences sur toute la frame.

```steps
{"items":[{"title":"Ouvrir les deux versions","body":"Ouvrez l’image (Ctrl+O), puis ajoutez sa référence (Ctrl+R). Vérifiez leurs dimensions et la frame choisie.","result":"L’atelier identifie la source et la référence."},{"title":"Comparer visuellement","body":"Ouvrez **Investigation** et choisissez **Comparer**. Examinez le côte à côte avec zoom synchronisé, puis essayez le rideau ou le clignotement. Utilisez le 1:1 pour examiner les pixels.","result":"Vous pouvez repérer une zone différente et la décrire en coordonnées image.","troubleshooting":"Si les images ne se superposent pas correctement, préparez des entrées alignées avant de conclure à partir d’une différence pixel à pixel."},{"title":"Mesurer la différence","body":"Choisissez la comparaison pixel à pixel dans les **Outils manuels**, vérifiez ses paramètres et lancez-la. Comparez sa carte à l’original en **Superposition**.","result":"La carte montre les différences de pixels. Elles peuvent venir de la compression, d’une conversion de couleur, d’un redimensionnement ou d’une retouche ; notez ces possibilités."},{"title":"Conserver l’observation","body":"Ajoutez une note à la pièce avec la référence utilisée, la zone examinée et les réglages de mesure. Exportez le rapport lorsque vous êtes prêt.","result":"Le [dossier d’enquête](doc:case-reports#case-file) conserve la note et le journal ; le rapport conserve les résultats exportés."}]}
```

## Révéler un détail avec les filtres d’examen {#examination-filters}

Objectif : examiner un motif peu visible tout en gardant le fichier source pour comparer. Ouvrez une image de démonstration, puis choisissez **Filtres d’examen** dans la famille Traitement d’image des **Outils manuels**.

1. Partez d’un préréglage ou ajoutez un filtre. Pour un faible écart d’intensité, essayez les niveaux ou la luminosité et le contraste ; pour un motif lié à une couleur, isolez un canal. L’aperçu et l’histogramme se mettent à jour en arrière-plan.
2. Ajoutez ou réglez un seul filtre à la fois. Les filtres s’appliquent de haut en bas ; notez leur ordre. Comparez le résultat à l’original en côte à côte, rideau ou clignotement.
3. Gardez uniquement les filtres utiles à l’explication du constat. L’aperçu interactif est limité à 4096 pixels de côté ; vérifiez en pleine résolution un détail proche de cette échelle.
4. Choisissez **Exporter l’image traitée (PNG)**. L’application recalcule en pleine résolution et consigne la chaîne dans le journal de l’enquête. Conservez l’export traité séparément de la source.

Résultat attendu : une image d’examen accompagnée d’une chaîne de filtres documentée. Un filtre peut amplifier une texture ordinaire ou des artefacts de compression ; vérifiez l’observation sur l’original et avec d’autres mesures.

## Utiliser un shader personnalisé {#custom-shader}

**Shader personnalisé** exécute sur le GPU un shader de calcul GLSL ou HLSL. Il demande une compilation avec Vulkan et `glslang` configuré dans les réglages. Partez d’un modèle fourni, modifiez `process(p)` pour renvoyer la couleur RVBA du pixel, puis compilez et lancez-le. Les fonctions `load(p)`, `luma(c)`, `image_width()` et `image_height()` sont fournies.

Une ligne telle que `// @param gain 0 10 1` crée un curseur ; son déplacement relance le shader sans recompilation. Les erreurs du compilateur indiquent les lignes du code saisi. Un shader peut aussi suivre la chaîne de filtres. Le rapport HTML reprend l’image traitée, sa description et le code du shader. Consultez le [dépannage GPU](doc:troubleshooting#gpu) s’il ne se lance pas.
