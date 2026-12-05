---
id: integration
title: Intégration C++ et MCP
description: Embarquer le moteur C++20 ou lancer des rapports locaux via CyToolsCore.
section: Intégration
order: 10
previous:
next:
sourceRevision: 4
---

## Intégrer la bibliothèque {#library}

Compilez et installez le moteur avec CMake, puis ajoutez le dossier d’installation à `CMAKE_PREFIX_PATH` dans le projet consommateur.

```cmake
find_package(CyImageLab CONFIG REQUIRED)
target_link_libraries(my_app PRIVATE CyImageLab::CyImageLab)
```

Avec un compilateur C++20, incluez `<cyimagelab/cyimagelab.hpp>`, ouvrez une image avec `Image::open`, puis appelez `Engine::analyze`. `report_json(report, false)` inclut les dimensions des cartes et omet leurs valeurs numériques. Les régions emploient les coordonnées des pixels décodés et les adresses en octets se rapportent au fichier d’origine.

`CyImageLab::UI` fournit des panneaux CyUI intégrables. Activez `CYIMAGELAB_BUILD_APP` pour compiler l’atelier Windows ou Linux et son lanceur MCP. Les analyseurs et codecs facultatifs se configurent séparément.

## Lancer un rapport via MCP {#mcp}

Configurez votre client MCP pour démarrer `CyImageLabMCP.exe` sous Windows ou `CyImageLabMCP` sous Linux avec l’argument `mcp`. Recherchez avec `cy_tools_search`, chargez le schéma choisi avec `cy_tools_describe`, puis appelez la fonction via `cy_tools_call`. La vue `categories` liste les groupes de l’API et leurs nombres de fonctions ; le filtre `category` limite la recherche. La découverte ne lance aucune analyse.

Appelez `image.analyze_image` avec `parameters.image` et éventuellement `parameters.reference`, puis choisissez `parameters.tasks` et `parameters.frame`. Le chemin doit être accessible sur la machine qui héberge l’outil.

```json
{"parameters":{"image":"C:/Images/demo.png","tasks":["metadata","manipulation","forensic"],"frame":0}}
```

Interrogez `jobs.get_job` avec l’identifiant renvoyé. Utilisez `artifacts.export_job` pour conserver le fichier JSON après l’analyse, puis appelez `tasks.finish_task` pour libérer les fichiers de la tâche. Chaque résultat de fonction native possède une enveloppe `result`. Les clients existants peuvent choisir `--mcp-catalog direct` pour conserver les noms `op_analyze_image`, `cy_get_job`, `cy_export_job` et `cy_finish_task`.

```diagram
{"type":"sequence","title":"Conserver le rapport avant de libérer une tâche","description":"Le client attend la fin de l’analyse, exporte le rapport, puis libère les fichiers de la tâche.","actors":[{"id":"client","label":"Client MCP"},{"id":"worker","label":"CyImageLab MCP"}],"messages":[{"from":"client","to":"worker","label":"image.analyze_image"},{"from":"worker","to":"client","label":"Identifiant du job","reply":true},{"from":"client","to":"worker","label":"jobs.get_job (jusqu’à la fin)"},{"from":"client","to":"worker","label":"artifacts.export_job"},{"from":"worker","to":"client","label":"Rapport JSON","reply":true},{"from":"client","to":"worker","label":"tasks.finish_task"}]}
```

`--stdio IMAGE [REFERENCE]` fixe les chemins d’entrée au démarrage ; l’appelant ne fournit que les tâches et la frame. Les outils manuels et les exports de plages binaires sont accessibles dans l’atelier et le moteur C++. L’opération MCP d’analyse couvre les tâches qu’elle déclare. Si un appel échoue, consultez le [diagnostic MCP](doc:troubleshooting#mcp).

## Filtrer et enchaîner les appels {#gateway}

Pour recevoir seulement les lignes utiles d’une commande, ajoutez `grep` à `cy_tools_call` avec `text` et, facultativement, `ignore_case`, `limit` et `context_lines`. Continuez avec `cy_resources_grep` en reprenant `resource.uri`, `nextCursor` et les mêmes options de recherche. La commande s’exécute une fois et son résultat complet reste privé et temporaire. Ne la relancez pas pour obtenir la page suivante.

Code Mode est activé par défaut lorsque l’installation inclut son moteur natif et expose `cy_tools_execute`. Utilisez `--no-code-mode` pour le désactiver. Son corps JavaScript peut appeler plusieurs fonctions enregistrées avec `await tools.call(name, arguments)` et retourner un petit résultat choisi. L’exécution appartient à l’application ; les droits, schémas et annulations restent appliqués. Les compilations sans moteur conservent les outils de découverte et d’appel simple.

## Découvrir la documentation {#documentation}

MCP expose par défaut un index pour le guide IA, une référence MCP lisible et le manuel CyDoc complet en anglais et en français. Retrouvez les liens avec `cy_tools_search` et `view:"documentation"`. Lisez les entrées marquées `readable:true` avec `cy_resources_read`. Les autres liens s’ouvrent avec le lecteur du client. La découverte charge uniquement les métadonnées ; elle n’ouvre ni ne télécharge les documents.

Utilisez `--no-documentation` pour désactiver l’index. L’opérateur peut choisir `--mcp-config FILE` pour configurer l’index et autoriser explicitement des ressources textuelles locales. Le fichier livré `mcp.example.json` présente les champs. CyDoc, Markdown, HTML, PDF, OpenAPI et les étiquettes de formats personnalisés sont acceptés comme liens. Ces options préservent le profil d’accès de l’installation et la propriété des fichiers de tâche.
