# Application CyImageLab

`CyImageLab.exe` ouvre les images et les références, lance les analyses en arrière-plan et affiche les rapports, cartes et annotations avec le module CyUI. L’application accepte aussi un fichier en argument ou par glisser-déposer.

Le [manuel utilisateur en français](../Documentation/Documentation.html#/fr/overview) et son [édition anglaise](../Documentation/Documentation.html#/en/overview) couvrent la [première analyse](../Documentation/Documentation.html#/fr/overview/first-analysis), les [tutoriels de comparaison](../Documentation/Documentation.html#/fr/investigation/compare-reference), les [enquêtes et rapports](../Documentation/Documentation.html#/fr/case-reports/exports) et le [dépannage](../Documentation/Documentation.html#/fr/troubleshooting). Le lecteur CyDoc 0.2.0 fonctionne hors ligne ; distribuer son dossier `Documentation` entier. **F1** l’ouvre dans la langue de l’application.

La fenêtre suit le déroulé d’une enquête. La barre supérieure rappelle le fichier ouvert et sa référence, et porte le bouton **Analyser (F5)** et le choix des **Analyses** à lancer. La barre latérale donne accès aux pages et aux outils manuels. **Aide → Raccourcis clavier** liste les raccourcis.

- **Vue d’ensemble** (Ctrl+1) accueille l’utilisateur sans image, avec les fichiers récents. Avec une image, elle réunit l’aperçu, l’état de l’analyse et ses points d’attention, l’origine C2PA et les scores des détecteurs IA, la fiche du fichier (format, dimensions, canaux, SHA-256 copiable) et le résumé de sa structure. Les points d’attention sont regroupés par analyseur, car leurs scores n’ont pas la même échelle. Chacun ouvre directement le constat correspondant dans Investigation. Une déclaration C2PA de génération ou de retouche suppose une validation `Valid` ou `Trusted`. Les scores DDA et UnivFD sont des scores bruts : le résumé met en évidence les valeurs à partir de 0,70 et signale une divergence si un autre détecteur est à 0,30 ou moins.
- **Investigation** (Ctrl+2) présente trois volets redimensionnables : les résultats regroupés par sujet avec leur statut, la visionneuse, puis l’inspecteur du résultat choisi (interprétation, cartes, onglets Constats, Champs et Fichier). Un clic droit sur un champ copie sa valeur.
- La visionneuse propose **Image**, **Carte**, **Superposition**, **Référence** et **Comparer**, le zoom (−, +, 1:1, ajuster) et l’opacité de la superposition. **Comparer** confronte l’image à la référence ou à la carte, côte à côte avec un zoom synchronisé, avec un rideau à faire glisser ou en clignotement. Tous les constats localisés sont encadrés, et les paires de blocs répétés sont reliées par un trait. Sous l’image, une bande affiche la position et les valeurs du pixel survolé, la légende de la carte et la valeur de la cellule. Les cartes de capteur, de compression et les statistiques par tuile suivent leurs positions originales. Le spectre peut se superposer pour une comparaison visuelle.
- **Structure du fichier** (Ctrl+3) affiche les blocs PNG, JPEG, WebP et GIF dans un tableau filtrable avec leur adresse et leur taille. La fiche du bloc indique son rôle, son CRC et ses champs décodés. HexView surligne le bloc choisi dans le fichier, avec des adresses absolues. Saisir une adresse en décimal ou avec le préfixe `0x`, puis choisir **Aller**. Les exports `.bin` portent sur le bloc, la plage affichée ou une sélection d’octets. L’explorateur reste accessible pour les autres formats.
- Les **outils manuels** (Ctrl+4) sont rangés par famille : indices de retouche, données cachées, traitement d’image et analyseurs locaux. Chaque outil présente ses paramètres à gauche, puis sa carte et ses constats à droite. La différence pixel à pixel demande une référence de mêmes dimensions. Le GPU peut être choisi pour les cartes compatibles.
- **Filtres d’examen** (famille Traitement d’image) enchaîne des filtres réglables, appliqués de haut en bas : niveaux, luminosité et contraste, inversion, égalisation globale ou adaptative (CLAHE), isolation d’un canal RVB, YCbCr, TSV ou Lab, contours (Sobel, Scharr, Prewitt, Laplacien), gradient de luminance, flou gaussien, médiane, extraction du bruit, accentuation, composantes principales, fausses couleurs, isohélie et seuil. Des préréglages servent de point de départ. Le résultat se recalcule en arrière-plan à chaque réglage, sur un aperçu limité à 4096 pixels de côté, avec son histogramme. La visionneuse compare l’image traitée à l’original en côte à côte, rideau ou clignotement. **Exporter l’image traitée (PNG)** recalcule en pleine résolution et note la chaîne dans le journal du dossier.
- **Shader personnalisé** exécute sur le GPU un shader de calcul écrit en GLSL ou en HLSL. Le code définit `process(p)`, qui renvoie la couleur RVBA du pixel `p` ; `load(p)`, `luma(c)`, `image_width()` et `image_height()` sont fournis. Chaque ligne `// @param nom minimum maximum défaut` crée un curseur : le déplacer relance le shader sans recompilation. Des modèles sont fournis (contours de Sobel, niveaux, résidu de bruit, amplification des couleurs, grille JPEG 8×8, inversion). Les erreurs du compilateur indiquent la ligne du code saisi. Le shader peut aussi s’appliquer après la chaîne de filtres. Il demande Vulkan et le chemin de `glslang` dans les réglages. Le rapport HTML reprend l’image traitée, sa description et le code du shader.
- Le **dossier d’enquête** (Ctrl+5) enregistre chaque image ouverte comme pièce, avec son SHA-256. Il conserve les notes par pièce et pour l’enquête, et tient un journal horodaté des ouvertures, analyses, outils et exports. Une fois enregistré en `.cycase` (Ctrl+S), il est réécrit à chaque modification. Si un fichier déjà consigné revient avec d’autres octets, l’écart est signalé et journalisé.
- Le **rapport HTML** (Ctrl+Maj+E) est un fichier autonome : fiche de la pièce, aperçu, origine, synthèse, cartes en images, constats, champs, notes et journal. Il s’imprime ou s’enregistre en PDF depuis le navigateur.
- L’export JSON (Ctrl+E) inclut la synthèse, les résultats et les dimensions des cartes. **Fichier → Inclure les valeurs des cartes dans les exports** ajoute leurs valeurs numériques.
- L’**assistant de configuration** s’ouvre au premier lancement et depuis **Aide**. Il règle la langue et le thème, indique les analyses prêtes et les outils externes trouvés, puis télécharge en un clic les modèles recommandés.
- **Réglages** (Ctrl+,) affiche les analyses disponibles et les composants requis. Les onglets **Modèles** et **Outils locaux** permettent de régler Python, le cache, les modèles activés et les chemins des outils. **Télécharger et activer** récupère et vérifie les poids du modèle choisi.

## Compiler sous Windows

Depuis un terminal développeur Visual Studio avec CMake 3.24 ou supérieur et Ninja.
Définissez `CYUI_SOURCE_DIR` vers une copie locale de [CyUI 1.3.0](https://github.com/MrMybal/CyUI/tree/1e9ed1f5fb6981fb54644184766c44a3cb93691e), à la révision `1e9ed1f5fb6981fb54644184766c44a3cb93691e`. Utilisez un nouveau dossier de compilation lorsque vous changez de copie de CyUI pour que CMake sélectionne aussi le backend Dear ImGui de cette copie.

Définissez `CYTOOLS_SOURCE_DIR` vers votre copie de CyToolsCore. Préparez son environnement Python et placez sa dépendance de compilation CyMCPSDK à côté de son dépôt ou indiquez-la au script avec `--core-sdk-source`.

La cible de bureau lie le client C++20 de CyModelHub. `CYIMAGELAB_CYMODELHUB_SOURCE_DIR` permet de choisir une copie locale. Sans copie locale, CMake récupère la révision [`bda477b`](https://github.com/MrMybal/CyModelHub/commit/bda477b76f563fef6b02213fe630a87530399c9f). Installez séparément le [service CyModelHub pour Windows x64](https://github.com/MrMybal/CyModelHub/releases/latest).

~~~powershell
& "$env:CYTOOLS_SOURCE_DIR/.venv/Scripts/python.exe" app/cytools/build_vision_core.py `
  --source "$env:CYTOOLS_SOURCE_DIR" --output out/cytoolscore-vision-wheels

cmake -S . -B out/desktop -G Ninja -DCMAKE_BUILD_TYPE=Release `
  -DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded `
  -DCYIMAGELAB_BUILD_APP=ON `
  -DCYIMAGELAB_CYUI_SOURCE_DIR="$env:CYUI_SOURCE_DIR" `
  -DCYIMAGELAB_CYTOOLS_SOURCE_DIR="$env:CYTOOLS_SOURCE_DIR" `
  -DCYIMAGELAB_CYTOOLS_WHEEL="$PWD/out/cytoolscore-vision-wheels/cytools_core-0.14.1+vision.2-py3-none-win_amd64.whl"
cmake --build out/desktop
ctest --test-dir out/desktop --output-on-failure
cmake --install out/desktop --prefix out/desktop-install --component CyImageLabApp
.\out\desktop-install\bin\CyImageLab.exe
~~~

Conserver `CyImageLab-data` et `Documentation` à côté des exécutables. Ouvrir le manuel avec **Aide → Manuel utilisateur** ou **F1**. Le paquet autonome de base utilise Direct3D 11 et les codecs Windows installés en complément du décodeur du moteur. ImageMagick peut étendre cette couverture. Le support RAW capteur, HEIF, code-barres et GPU suit les options CMake et les dépendances du moteur. Les décodeurs peuvent exposer des frames supplémentaires dans **Affichage → Frame**.

L’option `CYIMAGELAB_BUILD_APP` est désactivée par défaut. Le moteur et le module CyUI peuvent être intégrés séparément. La compilation de l’application utilise le wheel Windows x64 de CyToolsCore `0.14.1+vision.2` et un environnement CPython Windows x64 avec ses dépendances. Le script prépare une copie du commit de référence de CyToolsCore, applique [le correctif de vision](cytools/cytoolscore-vision.patch), puis construit le wheel. CyToolsCore intègre CyMCPSDK pendant cette étape. Une fois le wheel préparé, CMake n’a besoin que de CyToolsCore et de son environnement Python pour ce runtime. `CYIMAGELAB_CYTOOLS_WHEEL` et `CYIMAGELAB_CYTOOLS_PYTHON` définissent leurs emplacements. Le Python privé est livré dans `CyImageLab-data/cytools/runtime`.

## Compiler sous Linux

Utiliser GCC 13 ou ultérieur, CMake 3.24+, Ninja, SDL2, OpenGL et les en-têtes libcurl. Les sources des backends Dear ImGui Linux sont épinglées à la même révision que CyUI. Les options Vulkan et ZXing ajoutent leurs dépendances habituelles. L’application complète, le worker et MCP sont natifs ; le décodage Windows WIC reste propre à Windows.

Préparer un environnement Python 3.11+ avec `build`, `setuptools`, `wheel`, `jsonschema`, `psutil` et leurs dépendances, puis construire le wheel natif depuis les mêmes copies CyToolsCore/CyMCPSDK que sous Windows :

~~~sh
python app/cytools/build_vision_core.py --source "$CYTOOLS_SOURCE_DIR" \
  --core-sdk-source "$CYMCP_SOURCE_DIR" --output out/linux-wheels
cmake -S . -B out/linux -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCYIMAGELAB_BUILD_APP=ON -DCYIMAGELAB_WITH_CURL=ON \
  -DCYIMAGELAB_CYUI_SOURCE_DIR="$CYUI_SOURCE_DIR" \
  -DCYIMAGELAB_CYMODELHUB_SOURCE_DIR="$CYMODELHUB_SOURCE_DIR" \
  -DCYIMAGELAB_CYTOOLS_PYTHON="$(command -v python)" \
  -DCYIMAGELAB_CYTOOLS_WHEEL="$PWD/out/linux-wheels/cytools_core-0.14.1+vision.2-py3-none-linux_x86_64.whl"
cmake --build out/linux
ctest --test-dir out/linux --output-on-failure
cmake --install out/linux --prefix out/linux-install --component CyImageLabApp
~~~

Les tests graphiques Linux utilisent Xvfb. Pour la compilation distribuée, installer les dépendances d’exécution sur Ubuntu 24.04 :

~~~sh
sudo apt install libsdl2-2.0-0 libgl1 libopengl0 libvulkan1 zenity libcurl4t64 libssl3t64 libffi8 libsqlite3-0 libexpat1 zlib1g libbz2-1.0 liblzma5 libuuid1 libstdc++6
~~~

Le chargeur Vulkan est requis au démarrage de cette compilation ; les outils GPU demandent aussi un pilote Vulkan. Le runtime Python privé est livré avec l’application ; les poids et les dépendances des modèles d’analyse restent facultatifs.

### Installer ou utiliser le portable Linux

Rendre `CyImageLab-0.2.2-linux-x64-setup.run` exécutable avec `chmod +x`, puis le lancer. Pour le portable, extraire `CyImageLab-0.2.2-linux-x64-portable.zip` avec un outil conservant les permissions Unix, puis démarrer `bin/CyImageLab`. Le paquet cible Ubuntu 24.04 / glibc 2.39+ en x64. Le raccourci du menu des applications est créé par l’installateur.

Les éditions portables Windows et Linux placent leurs réglages, données, cache et journaux sous `UserData`. Leur `_cyinstall` et le lanceur `CyInstallerUpdate` restent avec la copie. Le dossier entier peut être déplacé. Une installation Linux ordinaire utilise `$XDG_CONFIG_HOME/CyImageLab/config.json`, ou `~/.config/CyImageLab/config.json` ; les données MCP utilisent `$XDG_DATA_HOME/CyImageLab/CyToolsCore`, ou `~/.local/share/CyImageLab/CyToolsCore`.

## Décrire et annoter une image

Après avoir ouvert une image, choisir **Vision IA**, sélectionner un fournisseur et saisir l’identifiant exact d’un modèle multimodal. Les options incluent Ollama, LM Studio, llama.cpp, les services compatibles Chat Completions, ainsi que les API OpenAI, Anthropic et OpenRouter. La réponse apparaît dans les résultats de vision. Les annotations sont remappées sur les coordonnées de la frame.

**Envoyer l’aperçu** transmet le PNG généré à partir des pixels décodés et la consigne au service sélectionné. Les coordonnées fournies par le modèle sont approximatives. Pour les fournisseurs hébergés, démarrer l’application avec la variable de clé API du fournisseur déjà définie. Une adresse personnalisée peut utiliser une variable explicitement choisie dans le dialogue. La connexion demande HTTPS pour les hôtes distants et accepte HTTP en boucle locale.

Le catalogue et les requêtes de vision utilisent l’API native de CyToolsCore. Le job renvoie la description et les coordonnées à CyUI. `CyImageLabWorker.exe` exécute les analyses forensiques locales et prépare les modèles locaux demandés par la CLI. La description externe est déclenchée depuis le dialogue **Vision IA**. L’analyse locale reste accessible via MCP, y compris avec les modèles déjà configurés.

## Utiliser le serveur MCP local

L’intégration utilise **CyMCPSDK 0.8.0** dans le wheel privé **CyToolsCore 0.14.1+vision.2**. La découverte différée est le mode par défaut : `cy_tools_search` recherche les fonctions et expose leurs catégories avec `view:"categories"`, `cy_tools_describe` charge un schéma, puis `cy_tools_call` appelle la fonction choisie. Les préfixes sont `image`, `communication`, `tool`, `runtime`, `models`, `jobs`, `tasks` et `artifacts`.

Le [guide IA](cytools/AgentGuide.md) et la [référence MCP avec exemples](cytools/MCP.md) décrivent le grep natif paginé, les ressources privées, Code Mode et la documentation à la demande. Les anciens clients peuvent conserver leurs commandes avec `mcp --mcp-catalog direct`. Dans le mode par défaut, leurs équivalents sont `image.analyze_image`, `jobs.get_job`, `artifacts.export_job` et `tasks.finish_task`, à appeler via `cy_tools_call`.

La construction du wheel active `CYMCP_BUILD_CODE_MODE=ON` et lie `CyMCP::CodeMode`. `build_vision_core.py --without-code-mode` retire ce module ; `--test` compile les tests natifs et les exécute en parallèle. Ajouter `--quickjs-source PATH` et `--curl-root PATH` pour une compilation hors ligne. `--insight` active CyInsightLib 0.1.1 ; `--insight-source PATH` fournit sa copie locale. Les sources Git du Core et du SDK sont extraites à des commits figés ; les modifications des dépôts voisins ne sont pas compilées.

Au lancement, Code Mode est actif par défaut si le moteur est compilé et expose `cy_tools_execute`. `--no-code-mode` le désactive. Un wheel sans moteur conserve automatiquement `ToolGateway`. L’index documentaire actif par défaut expose le guide et la référence comme ressources lisibles et indexe le manuel CyDoc bilingue. `--mcp-config FILE` permet un index personnalisé et des ressources locales explicitement choisies ; voir [mcp.example.json](cytools/mcp.example.json). Aucun document n’est chargé pendant la découverte. `--no-documentation` désactive l’index. Les clients CLI passent par leur connexion MCP native ; un attachement dynamique dépend de l’adaptateur réellement utilisé.

`CYTOOLS_TRACE_FILE` demande une capture facultative dans une compilation instrumentée. L’application possède une seule session, fermée après les hôtes et leurs workers. Les noms de traces sont statiques ; paramètres, scripts, liens et résultats restent hors capture. Le grep et JavaScript s’exécutent dans le SDK natif, sans processus auxiliaire pour ces fonctions. Le runtime Python existant reste responsable des tâches et de leurs workers d’analyse. Windows et Linux gardent leur hôte de bureau ; Android est limité au moteur et à la passerelle C++ portables, sans prétendre fournir cet hôte de bureau.

Pour tester un wheel compilé sans Code Mode, configurer l’application avec `-DCYIMAGELAB_TEST_CODE_MODE=OFF`, puis lancer `ctest --test-dir out/desktop --output-on-failure --parallel 4`. Les tests couvrent découverte, catégories, documents différés, grep paginé, appels simples, export et nettoyage ; la variante avec le module ajoute une chaîne de plusieurs API.

Le client MCP lance `CyImageLabMCP.exe` avec la commande `mcp`. La découverte `cy_tools_search` permet de trouver `image.analyze_image`, à appeler via `cy_tools_call`. Elle reçoit le chemin local de l’image, une référence facultative, les tâches et la frame. CyToolsCore importe les fichiers dans la tâche et retourne l’identifiant du job. `jobs.get_job` permet de lire les résultats et `artifacts.export_job` de conserver le rapport JSON avant `tasks.finish_task`. Le rapport contient les constats, les champs et les dimensions des cartes.

~~~json
{
  "mcpServers": {
    "cyimagelab": {
      "command": "D:/chemin/bin/CyImageLabMCP.exe",
      "args": ["mcp"]
    }
  }
}
~~~

Exemple d’appel de l’analyse via `cy_tools_call`.

~~~json
{"name":"cy_tools_call","arguments":{"name":"image.analyze_image","arguments":{"parameters":{"image":"D:/images/source.jpg","tasks":["metadata","manipulation","forensic"],"frame":0}}}}
~~~

Avec `--stdio IMAGE [REFERENCE]`, l’opérateur fixe les fichiers au démarrage et le client fournit seulement `tasks` et `frame` dans `parameters`. Les transports et commandes supplémentaires de CyToolsCore sont accessibles via `CyImageLabMCP.exe --help`.

Le contrat CyToolsCore couvre l’analyse par tâches et la description externe du dialogue Vision IA. Les outils manuels et les exports de plages binaires restent accessibles dans CyUI et via le moteur C++20. Le catalogue et les poids locaux restent gérés par le mécanisme existant de CyImageLab.

## Installation Windows avec CyInstaller

Lancer `CyImageLab-<version>-win-x64-setup.exe`. L’installation se fait pour l’utilisateur courant et ajoute un raccourci **CyImageLab** au menu Démarrer. Choisir un dossier dédié, par défaut `%LOCALAPPDATA%/Programs/CyImageLab`. `install.allow_custom_dir` est explicitement activé ; `install.default_dir` est omis pour conserver les parents habituels du moteur et le seul nom `CyImageLab` en dossier final. Le RUN Linux propose `~/.local/opt/CyImageLab`. Aucun suffixe d’intégration ne doit être ajouté. La [procédure de changement d’emplacement](../Documentation/Documentation.html#/fr/troubleshooting/install-location) conserve les données sans renommer artificiellement une installation gérée.

Les réglages et modèles du profil Windows sont repris automatiquement, y compris lorsque l’ancienne version portable utilisait ce profil. Si elle utilisait un fichier `bin/CyImageLab-data/config.json` ou l’argument `--config`, conserver ce fichier. Pour migrer ses réglages vers le profil Windows, vérifier ses chemins relatifs et sauvegarder le fichier de profil existant avant de le remplacer. Les fichiers d’enquête `.cycase` restent à l’emplacement choisi à leur enregistrement.

Dans une installation gérée, **Aide → Rechercher des mises à jour** lance une vérification. CyInstaller présente les notes et propose l’installation. CyImageLab demande d’enregistrer l’enquête avant de se fermer et confirme le bon démarrage de la version relancée. CyInstaller peut restaurer la version précédente après plusieurs démarrages sans confirmation.

Les fichiers de la release sont contrôlés par SHA-256, en mode GitHub sans signature de l’éditeur. Si le dépôt est privé, téléchargez manuellement l’installateur hors ligne ou le portable complet avec une connexion GitHub. Une installation en mode GitHub peut recevoir un nouvel installateur hors ligne ; pour la 0.1.0 Ed25519, suivez d’abord la procédure de migration conservant les données. La recherche en ligne réclame des fichiers de release accessibles sans authentification et les vérifications automatiques sont désactivées pour ce paquet.

Pour utiliser le ZIP portable, l’extraire dans un nouveau dossier et démarrer `bin/CyImageLab.exe`. Les licences figurent dans `LICENCES`, dans les notices du produit et dans les métadonnées des dépendances Python. Le paquet Visual Studio contient les DLL redistribuables Microsoft Visual C++ utilisées par le transport natif de CyToolsCore.

### Produire les paquets en mode GitHub

Le moteur est épinglé dans [.cyinstaller/engine.lock.json](../.cyinstaller/engine.lock.json). Téléchargez les archives de cette release CyInstaller et vérifiez leur SHA-256 avec ce fichier et le SHA256SUMS publié avant d’exécuter le CLI correspondant au système. Conservez son interface à côté. Le manifeste applicatif utilise explicitement `"signing": {"mode": "github"}` ; aucune clé ni option `--key` n’est nécessaire. Ne changez pas l’identifiant applicatif ni ses chemins de données.

~~~powershell
cmake --install out/desktop --prefix out/stage --component CyImageLabApp
cyinstall manifest validate .cyinstaller/cyinstaller.json
cyinstall release --manifest .cyinstaller/cyinstaller.json --changelog CHANGELOG.md `
  --app-dir out/stage --version 0.2.2 --out out/release-0.2.2/assets --no-websetup
~~~

Générez la partie Linux avec le moteur Linux depuis WSL et le staging Linux : `.run`, `.deb` et portable sont déclarés dans le manifeste. Assemblez les assets des deux systèmes, régénérez le `release-manifest` commun et `SHA256SUMS.txt`. Publiez aussi les moteurs et les payloads portables. Aucun `update.json.sig` n’est produit en mode GitHub.

La publication se fait localement sans GitHub Actions. Les recherches et téléchargements de mises à jour en ligne nécessitent des assets accessibles sans authentification ; un dépôt privé demande un téléchargement manuel authentifié des paquets hors ligne. La [migration depuis la confiance Ed25519](../Documentation/Documentation.html#/fr/troubleshooting/update-migration) passe par une désinstallation standard conservant les données et le nouvel installateur ; ne forcez pas la confiance GitHub dans l’ancien état.

## Paramètres et modèles locaux

Les réglages sont enregistrés dans `%LOCALAPPDATA%/CyImageLab/config.json`. Une copie portable peut placer son propre `config.json` dans `CyImageLab-data`. Les deux exécutables acceptent aussi `--config CHEMIN` en priorité. Les chemins relatifs du JSON sont résolus depuis le dossier de ce fichier. Un exemplaire minimal figure dans [config.example.json](config.example.json).

| Paramètres | Rôle |
| --- | --- |
| `language`, `theme` | Langue `en` ou `fr` et thème CyUI initial. |
| `ai` | Fournisseur et paramètres initiaux du dialogue Vision IA. `credential_env` contient le nom facultatif de la variable d’environnement. |
| `imagemagick`, `exiftool`, `c2patool`, `tesseract` | Chemins des outils locaux facultatifs. `c2pa_trust`, `ocr_languages` et `tessdata` complètent ces réglages. |
| `libraw`, `libheif` | Bibliothèques dynamiques des analyseurs natifs si l’option correspondante a été activée à la compilation. |
| `glslang`, `shader_language` | Compilateur et langage `glsl` ou `hlsl` pour les analyses GPU et le langage proposé par défaut au shader personnalisé, si le moteur a été compilé avec Vulkan. |
| `plugins` | Tableau de chemins de plugins natifs à charger explicitement. |
| `python`, `device`, `model_profiles`, `sam_refiner` | Interpréteur, périphérique et profils d’analyse locale activés. `sam_refiner` s’applique à Florence-2 et Qwen2.5-VL. |
| `cymodelhub_service` | Chemin facultatif de `CyModelHubService.exe`. Le client utilise aussi `CYMODELHUB_SERVICE` et la découverte locale. |
| `model_cache`, `catalog`, `worker` | Ancien cache des poids et chemins facultatifs pour remplacer le catalogue de profils ou le worker fourni. |

Dans **Réglages → Modèles**, **Actualiser le catalogue CyModelHub** relit les modèles du service. Activez un profil compatible. CyImageLab exige la révision du dépôt lorsqu’elle est connue, la taille et le SHA-256 de chaque fichier. Les profils prêts ouvrent directement les chemins partagés en lecture seule. Les anciens fichiers du cache local restent utilisables.

**Télécharger et activer** confie le téléchargement à CyModelHub ou rejoint une installation en cours. CyImageLab laisse le service actif à sa fermeture. Les profils CAT-Net, WAM et SAFIRE sont aussi accessibles via la CLI et nécessitent un environnement Python configuré.

~~~powershell
.\out\desktop-install\bin\CyImageLabMCP.exe --download-model catnet-v2
.\out\desktop-install\bin\CyImageLabMCP.exe --download-model wam-mit
.\out\desktop-install\bin\CyImageLabMCP.exe --download-model safire
~~~
