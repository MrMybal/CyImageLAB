# Générer le manuel CyImageLab

[English](README.md)

Ce dossier contient les sources de rédaction. Les lecteurs ouvrent [Documentation.html](../Documentation/Documentation.html#/fr/overview) ; les consignes pour assistants sont générées séparément dans `Documentation/DocAI.md`.

L’outillage utilise **CyDoc 0.2.0**, branche main, commit [`9837f815cdaa67e3206f68e15d04f4700f040dbf`](https://github.com/MrMybal/CyDoc/commit/9837f815cdaa67e3206f68e15d04f4700f040dbf), fixé dans [cydoc.lock.json](cydoc.lock.json). La version de l’application et du manuel est 0.2.0. CyDoc n’est pas publié sur npm : utilisez une copie compilée avec ses dépendances installées et Node.js 22 ou ultérieur. Préparez cette copie avec `npm ci` et `npm run build` selon son guide `ai/INTEGRATION.md`.

Depuis la racine de CyImageLab, définissez `CYDOC_SOURCE_DIR` vers cette copie, puis lancez :

```powershell
node .CyDocBuild/tools/build.mjs build
node .CyDocBuild/tools/build.mjs check
```

Les deux commandes valident et écrivent `Documentation` ; `check` n’est pas en lecture seule. Le script vérifie la révision exacte de l’outillage, appelle la véritable CLI CyDoc, copie sa licence, applique les métadonnées HTML de l’application et consigne la version du lecteur dans `DocData/cydoc-version.json`. Il vérifie ensuite les contrats de l’export. Il ne modifie pas la copie de CyDoc, n’utilise pas GitHub Actions et ne publie rien.

Pour un export déjà généré :

```powershell
node .CyDocBuild/tools/verify.mjs
node .CyDocBuild/tools/browser-check.mjs
```

La seconde commande utilise un navigateur Chromium sans fenêtre via son canal de débogage et ouvre le véritable lecteur en `file://`, sans serveur ni prise de contrôle du bureau. Définissez `CYDOC_BROWSER` vers un exécutable Chrome/Edge s’il n’est pas trouvé à un emplacement Windows standard. Les captures et résultats vont dans les fichiers ignorés `internal/qa/`. Le lancement natif de l’application, F1 et les autres appareils cibles demandent une vérification distincte ; ce test sans fenêtre ne valide pas ces comportements.

Modifiez les sources anglaises dans `manual/en` et leurs traductions françaises complètes dans `manual/fr`. Conservez les mêmes identifiants, ancres explicites, identifiants de médias/nœuds/ports, parents et destinations de parcours. Incrémentez `revision` en anglais lorsque le sens change, puis actualisez `sourceRevision` en français après traduction. [compatibility.json](compatibility.json) conserve les routes et l’identité du média de l’export précédent, y compris les ancres de lignes de code générées.

Conservez les médias dans `assets` avec des références logiques `assets/...`. Seuls `image` et `graph` sont activés ; les schémas statiques sont compilés en SVG. N’ajoutez ni sources brutes, ni instructions de génération, ni consignes pour assistants, ni journaux de vérification aux pages utilisateur. Gardez les notes de travail sous `internal`, hors des racines de contenu. Le [comparatif de migration](internal/UPDATE-0.2.0.md) consigne les choix d’intégration.

Distribuez le dossier `Documentation` complet ; les règles de copie et d’installation existantes le prévoient déjà. Gardez-le à côté des exécutables. Ne distribuez pas `.CyDocBuild`. Pour une distribution neuve, générez depuis une copie ou une arborescence de sortie neuve afin d’éviter les anciens médias résiduels. Modifiez les sources et régénérez au lieu de retoucher les bundles ou manifestes.
