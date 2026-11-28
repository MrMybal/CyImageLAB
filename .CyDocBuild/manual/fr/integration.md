---
id: integration
title: Intégration C++ et MCP
description: Embarquer le moteur C++20 ou lancer des rapports locaux via CyToolsCore.
section: Intégration
order: 10
previous:
next:
sourceRevision: 2
---

## Intégrer la bibliothèque {#library}

Compilez et installez le moteur avec CMake, puis ajoutez le dossier d’installation à `CMAKE_PREFIX_PATH` dans le projet consommateur.

```cmake
find_package(CyImageLab CONFIG REQUIRED)
target_link_libraries(my_app PRIVATE CyImageLab::CyImageLab)
```

Avec un compilateur C++20, incluez `<cyimagelab/cyimagelab.hpp>`, ouvrez une image avec `Image::open`, puis appelez `Engine::analyze`. `report_json(report, false)` inclut les dimensions des cartes et omet leurs valeurs numériques. Les régions emploient les coordonnées des pixels décodés et les adresses en octets se rapportent au fichier d’origine.

`CyImageLab::UI` fournit des panneaux CyUI intégrables. Activez `CYIMAGELAB_BUILD_APP` pour compiler l’atelier Windows et son lanceur MCP. Les analyseurs et codecs facultatifs se configurent séparément.

## Lancer un rapport via MCP {#mcp}

Configurez votre client MCP pour démarrer `CyImageLabMCP.exe` avec l’argument `mcp`. Appelez `op_analyze_image` avec `parameters.image` et éventuellement `parameters.reference`, puis choisissez `parameters.tasks` et `parameters.frame`. Le chemin doit être accessible sur la machine qui héberge l’outil.

```json
{"parameters":{"image":"C:/Images/demo.png","tasks":["metadata","manipulation","forensic"],"frame":0}}
```

Interrogez `cy_get_job` avec l’identifiant renvoyé. Utilisez `cy_export_job` pour conserver le fichier JSON après l’analyse, puis appelez `cy_finish_task` pour libérer les fichiers de la tâche.

```diagram
{"type":"sequence","title":"Conserver le rapport avant de libérer une tâche","description":"Le client attend la fin de l’analyse, exporte le rapport, puis libère les fichiers de la tâche.","actors":[{"id":"client","label":"Client MCP"},{"id":"worker","label":"CyImageLab MCP"}],"messages":[{"from":"client","to":"worker","label":"op_analyze_image"},{"from":"worker","to":"client","label":"Identifiant du job","reply":true},{"from":"client","to":"worker","label":"cy_get_job (jusqu’à la fin)"},{"from":"client","to":"worker","label":"cy_export_job"},{"from":"worker","to":"client","label":"Rapport JSON","reply":true},{"from":"client","to":"worker","label":"cy_finish_task"}]}
```

`--stdio IMAGE [REFERENCE]` fixe les chemins d’entrée au démarrage ; l’appelant ne fournit que les tâches et la frame. Les outils manuels et les exports de plages binaires sont accessibles dans l’atelier et le moteur C++. L’opération MCP d’analyse couvre les tâches qu’elle déclare. Si un appel échoue, consultez le [diagnostic MCP](doc:troubleshooting#mcp).
