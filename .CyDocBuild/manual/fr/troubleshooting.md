---
id: troubleshooting
title: Résoudre un problème
description: Partir d’un symptôme, vérifier sa cause et confirmer la résolution du problème.
section: Espace de travail
parent: overview
order: 5
previous: vision#local-models
next:
sourceRevision: 4
---

## Une image n’a pas d’aperçu {#image-preview}

Vérifiez la frame choisie et le diagnostic du décodeur. PNG, JPEG, GIF et BMP disposent d’un décodage intégré ; des formats comme WebP et TIFF dépendent des adaptateurs disponibles, des codecs Windows ou d’outils configurés comme ImageMagick. Installez le composant facultatif adapté ou examinez les pixels d’une copie prise en charge, en conservant l’original pour l’analyse des octets. Un décodage réussi affiche les dimensions et l’aperçu. **Structure du fichier** peut rester utile même sans pixels décodés.

## Une analyse est indisponible ou échoue {#unavailable-analysis}

Ouvrez **Réglages → Disponibilité** et lisez le prérequis de l’analyseur. Configurez l’exécutable ou la bibliothèque manquante dans **Outils locaux**, ou activez le modèle requis dans **Modèles**. Enregistrez les réglages et relancez l’analyse. La réussite se traduit par un résultat terminé avec ses propres constats ou champs ; une liste vide de constats ne prouve pas à elle seule qu’une analyse en échec a réussi.

## Un modèle local ne fonctionne pas {#models}

| Symptôme | Vérification et remède | Confirmation |
| --- | --- | --- |
| CyModelHub indisponible | Installer le service ou renseigner le chemin de son exécutable, puis actualiser le catalogue. | Le service répond ; les profils compatibles affichent leur état actuel. |
| Fichiers absents ou installation en cours | Choisir **Télécharger et activer**, ou laisser finir l’installation en cours, puis actualiser. | **Fichiers partagés prêts** ou **Fichiers présents** apparaît. |
| Modèle non vérifié, incompatible ou ambigu | Lire le diagnostic. Utiliser les fichiers et la révision exacts du profil, avec les tailles et SHA-256 attendus ; un nom ressemblant ne suffit pas. | Le profil compatible devient prêt. |
| Poids prêts mais inférence en échec | Vérifier l’exécutable Python choisi et les dépendances du modèle. Essayer `cpu` si le périphérique CUDA sélectionné est indisponible. | L’analyse se termine après enregistrement des réglages et nouvelle exécution. |

Les poids de l’ancien cache local restent pris en charge. Changer le chemin du service ou télécharger les poids n’installe pas les paquets Python nécessaires au profil. Consultez la [configuration des modèles](doc:vision#local-models).

## Vision IA ne renvoie pas de description {#vision-request}

Vérifiez l’identifiant exact du modèle multimodal, le fournisseur et l’adresse du service. Pour un fournisseur hébergé, définissez sa variable d’environnement de clé API avant de démarrer CyImageLab ; pour une adresse personnalisée, configurez aussi le nom de cette variable dans le dialogue. Les hôtes distants demandent HTTPS ; HTTP est accepté en boucle locale. Lisez le diagnostic de requête avant de réessayer. La réussite produit un résultat de vision avec une description ; les annotations dépendent de la réponse du modèle.

## Une carte manque ou semble décalée {#maps}

Sélectionnez un résultat contenant une carte, puis cette carte et **Carte** ou **Superposition**. Vérifiez la frame et les dimensions de la référence. Les cartes spatiales suivent les pixels ou les tuiles de l’image ; un spectre utilise des coordonnées fréquentielles et ne désigne pas une position sur l’original. Dans un export JSON, activez **Inclure les valeurs des cartes dans les exports** pour conserver les cellules numériques. La carte choisie, sa légende et les valeurs au survol doivent correspondre au résultat sélectionné.

## Un outil GPU ou un shader ne se lance pas {#gpu}

Vérifiez que la compilation inclut Vulkan, que le pilote GPU est disponible et que `glslang` désigne le compilateur de shaders. Pour une erreur de shader personnalisé, corrigez le GLSL ou HLSL saisi à la ligne indiquée. Essayez un modèle fourni pour distinguer un problème de configuration d’une erreur dans votre code. La réussite produit un aperçu traité ou une carte de mesure.

## Le manuel s’ouvre sans contenu ou sans images {#manual-files}

Conservez `Documentation.html`, `DocAI.md` et le dossier `DocData` entier sous `Documentation`, à côté des exécutables. Extrayez complètement un ZIP portable avant de le lancer. Ouvrez directement `Documentation.html` dans un navigateur ou appuyez sur F1 dans l’atelier. Le lecteur ne demande aucun serveur. L’arbre des pages, le choix anglais/français et l’illustration PNG doivent s’afficher. Recherchez avec Ctrl+K ; effacez les filtres si une page semble absente. Les règles de stockage du navigateur peuvent affecter les favoris et notes enregistrés.

## Une enquête ou un export ne s’enregistre pas {#save-report}

Vérifiez le dossier de destination et le droit d’écriture, choisissez un nouveau nom, puis réessayez. Ouvrez le `.cycase`, HTML ou JSON enregistré pour confirmer son contenu. Conservez les fichiers images d’origine lorsque vous déplacez une enquête. Le [tableau des exports](doc:case-reports#exports) explique ce que chaque format préserve.

## Un job MCP échoue ou son rapport disparaît {#mcp}

Vérifiez le chemin de `CyImageLabMCP.exe` et l’argument `mcp`, puis l’accès au chemin de l’image sur la machine hébergeant l’outil. Avec `--stdio`, les chemins d’entrée sont fixés au démarrage. Interrogez `jobs.get_job` jusqu’à la fin et conservez le résultat avec `artifacts.export_job` avant que `tasks.finish_task` libère les fichiers. La réussite fournit un rapport JSON exporté avec les résultats des tâches demandées.

Si le problème persiste, indiquez la version de l’application, les étapes, le diagnostic de l’analyseur et un exemple partageable dans le [suivi des problèmes](https://github.com/MrMybal/CyImageLAB/issues). Retirez le contenu privé et les identifiants secrets du signalement.

## Installation et mises à jour {#updates}

La version 0.2.2 utilise CyInstaller en mode GitHub explicite : HTTPS et contrôles d’intégrité SHA-256, sans signature cryptographique de l’éditeur. Utilisez **Aide → Rechercher des mises à jour** dans une installation, ou l’outil de mise à jour fourni avec une copie portable. Enregistrez le travail lorsque la fermeture est demandée ; l’outil conserve les données de cette copie et relance l’application. La mise à jour portable reste propre à cette copie, même après déplacement de son dossier entier.

Téléchargez l’installateur hors ligne ou le ZIP portable complet depuis la release. Les recherches et téléchargements en ligne demandent des fichiers de release accessibles sans authentification. Si le dépôt est privé, téléchargez manuellement avec une connexion GitHub. Aucun jeton GitHub n’est enregistré dans l’application. Le ZIP portable-payload sert à l’updater ; pour utiliser l’application, extrayez le `-portable.zip` complet.

Sous Ubuntu 24.04 x64, choisissez l’installateur utilisateur `.run` ou le paquet système `.deb`. Installez le fichier Debian téléchargé avec `sudo apt install ./CyImageLab-0.2.2-linux-x64.deb` ; APT gère ses dépendances. Aucun dépôt APT éditeur n’est ajouté. Les deux formats utilisent les réglages utilisateur XDG habituels. Conservez les `.cycase` et les images originales dans vos dossiers de documents.

### Choisir le dossier d’installation {#install-location}

L’installateur utilisateur Windows propose `%LOCALAPPDATA%/Programs/CyImageLab` ; le `.run` Linux propose `~/.local/opt/CyImageLab`. Le dossier final porte le nom `CyImageLab` ; vous pouvez choisir un autre emplacement dédié et accessible en écriture dans le setup. Program Files n’est pas imposé. Le `.deb` utilise son emplacement fixe `/opt/mrmybal.cyimagelab` géré par le paquet ; choisissez le `.run` pour personnaliser l’emplacement sous Linux.

Un changement de valeur par défaut pour les nouvelles installations ne déplace pas une installation existante. Son updater conserve la destination enregistrée. Ne renommez pas son dossier et ne modifiez ni les reçus ni les chemins du registre. Pour changer l’emplacement installé, sauvegardez réglages, enquêtes et images originales, fermez l’application, désinstallez normalement en conservant les données, attendez la fin de la désinstallation, puis installez dans le dossier disponible choisi et vérifiez vos données. Une cible non vide ne justifie pas l’ajout d’un suffixe d’installateur. Une copie portable peut être déplacée en entier avec `_cyinstall` et `UserData`.

### Migrer depuis la version 0.1.0 {#update-migration}

La version 0.1.0 a adopté la confiance Ed25519. Son updater doit refuser le passage au mode GitHub non signé ; remplacer son manifeste de confiance ou forcer une mise à jour ordinaire n’est pas pris en charge. Enregistrez l’enquête, fermez l’application et sauvegardez `%LOCALAPPDATA%/CyImageLab`, vos enquêtes et les images originales. Désinstallez la 0.1.0 par la désinstallation standard en conservant les données, puis lancez le nouvel installateur hors ligne. L’identifiant applicatif et le chemin des réglages restent identiques. Vérifiez que la nouvelle version retrouve vos réglages et ouvre l’enquête. Gardez la sauvegarde jusqu’à cette vérification.

Pour une ancienne copie portable, extrayez le nouveau ZIP portable complet dans un dossier distinct et copiez-y votre `UserData`, les deux copies étant fermées. Gardez l’ancienne copie jusqu’à vérification des réglages et enquêtes. Ne copiez pas son ancien `_cyinstall` et ne remplacez pas les métadonnées de confiance.
