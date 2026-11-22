# CyImageLab

Bibliothèque C++20 sous licence MIT pour l’analyse forensique d’images. Le moteur s’intègre dans une application avec CMake. Il accepte un fichier ou une copie en mémoire et fournit des résultats structurés utilisables dans une interface, un rapport ou une analyse par lot.

## Compiler et intégrer

Utiliser CMake 3.21 ou supérieur avec un compilateur C++20. Sous Windows, les commandes suivantes s’exécutent depuis un terminal développeur Visual Studio avec Ninja.

~~~sh
cmake -S . -B out/build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build out/build
ctest --test-dir out/build --output-on-failure
cmake --install out/build --prefix out/install
~~~

Dans le projet consommateur, indiquer ce préfixe via CMAKE_PREFIX_PATH.

~~~cmake
find_package(CyImageLab CONFIG REQUIRED)
target_link_libraries(mon_application PRIVATE CyImageLab::CyImageLab)
~~~

Pour une intégration par les sources, utiliser add_subdirectory(CyImageLab) et la même cible.

Pour intégrer une visionneuse et des panneaux de rapport dans une application CyUI, ajouter la cible séparée `CyImageLab::UI`. [Guide du module d’interface](ui/README.md)

Pour lancer l’atelier d’analyse autonome sous Windows, activer `CYIMAGELAB_BUILD_APP`. L’application utilise CyUI pour l’interface et CyToolsCore pour les fournisseurs de vision IA et le serveur MCP local. [Compilation et configuration de l’application](app/README.md)

~~~cpp
#include <cyimagelab/cyimagelab.hpp>

#include <iostream>

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    const auto image = cyimagelab::Image::open(argv[1]);
    const cyimagelab::Engine engine;
    const auto report = engine.analyze(image);
    std::cout << cyimagelab::report_json(report, false) << '\n';
}
~~~

Le second argument de report_json désactive l’inclusion des valeurs de cartes et conserve leurs dimensions. Les positions en octets se rapportent au fichier original. Les régions se rapportent aux pixels renvoyés par le décodeur, avant toute transformation d’affichage réalisée par l’application.

## Formats d’image

| Décodeur | Couverture |
| --- | --- |
| Intégré via stb | JPEG, PNG, BMP, GIF, TGA, PSD composite, PNM binaire, Radiance HDR et Softimage PIC. Le décodeur retourne des échantillons 8 bits, 16 bits ou flottants selon le format. La première image est utilisée pour un fichier animé. |
| Adaptateur ImageMagick 7 | WebP, TIFF multipage, AVIF, HEIF, JPEG XL, JPEG 2000, OpenEXR, RAW et autres formats selon l’installation et sa politique. Le cadre demandé est renvoyé en RGBA 16 bits pour les analyses de pixels. |
| Décodeur fourni par l’application | Ajouter un Decoder pour lire un format supplémentaire ou conserver une représentation native, par exemple les plans RAW, les canaux HDR ou les calques d’un document. |

Engine::decoder_formats liste les capacités annoncées par les décodeurs enregistrés. La lecture effective dépend de la variante du format, de la disponibilité des codecs et de la frame demandée. Engine::decode signale ces limites par Error. Les modules opérant sur les octets d’origine peuvent fonctionner indépendamment du décodage.

## Analyseurs

| Fonction | API |
| --- | --- |
| Format détecté par signature, intégrité des octets | Image::format, Image::digest, sha256 |
| Structure PNG, JPEG, WebP et GIF, CRC PNG, commentaires, données après la fin de l’image | inspect_file et analyseur intégré |
| Retouches et comparaison | noise_residual, jpeg_error_levels, repeated_blocks et difference. Les blocs sont recherchés à l’identique, sur la grille de luminance. Fournir AnalysisOptions::reference pour la comparaison. |
| Plans de bits et extraction de données | bit_plane et extract_bits. BitStreamOptions choisit les canaux, les bits, le parcours et le sens d’empaquetage. Une conversion de format ou de canaux peut modifier les bits. |
| Métadonnées EXIF, XMP et IPTC | make_exiftool_analyzer avec un exécutable ExifTool |
| Manifeste embarqué et état de validation C2PA | make_c2pa_analyzer avec c2patool 0.29 ou supérieur et, au besoin, un fichier PEM local de confiance |
| QR, Data Matrix, codes-barres | make_barcode_analyzer avec CYIMAGELAB_WITH_ZXING=ON et ZXing-C++ 3 |
| OCR et positions des mots | make_tesseract_analyzer avec Tesseract et les données linguistiques correspondantes |
| Empreinte de caméra expérimentale | estimate_camera_fingerprint sur des références alignées, camera_correlation et recherche par PCE avec match_camera_pce |
| Modèles IA externes | ModelStore, make_model_analyzer, make_onnx_image_analyzer et run_onnx |

Une analyse peut terminer avec un résultat, une absence de conclusion, un format non pris en charge, un outil indisponible ou une erreur. Les cartes de recompression, blocs répétés, corrélations caméra et scores IA sont des mesures à interpréter. La corrélation caméra utilise un résidu spatial simple et requiert des références acquises avec la même géométrie et la même chaîne de traitement. Le seuil d’attribution reste à calibrer sur le corpus d’utilisation. Le rapport C2PA expose les états du vérificateur. Un statut completed indique que le module a renvoyé son rapport.

Sous Windows, native_process_runner exécute les outils par arguments avec des limites de durée et de sortie. Les autres plateformes peuvent fournir un ProcessRunner. Les exécutables sont installés par l’application. Fournir une politique ImageMagick adaptée aux formats d’entrée autorisés. L’adaptateur C2PA désactive les recherches de manifestes distants, les requêtes OCSP et le décodage des assertions d’identité.

~~~cpp
#include <cyimagelab/tools.hpp>

cyimagelab::Engine engine;
const auto runner = cyimagelab::native_process_runner();
engine.add_decoder(cyimagelab::make_imagemagick_decoder(magick_path, runner));
engine.add_analyzer(cyimagelab::make_exiftool_analyzer(exiftool_path, runner));
engine.add_analyzer(cyimagelab::make_c2pa_analyzer(c2patool_path, runner, trust_list_path));
engine.add_analyzer(cyimagelab::make_tesseract_analyzer(tesseract_path, runner, "fra+eng"));
~~~

Configurer les analyseurs avant de partager un Engine entre threads. Les extensions fournies par l’application contrôlent la réentrance de leurs propres opérations.

## Modèles installés à la demande

L’application fournit un ModelArtifact par fichier avec l’identifiant, la version, le nom, l’URL HTTPS, la taille exacte, le SHA-256 et la licence. ModelStore::install écrit par flux et publie le fichier dans le cache après vérification de la taille et du hash. Les poids, les jeux de données et ONNX Runtime sont distribués séparément. L’analyse lit le cache et retourne unavailable si un fichier vérifié manque. Le téléchargement se déclenche par un appel explicite de l’application.

~~~cpp
#include <cyimagelab/onnx.hpp>
#include <cyimagelab/tools.hpp>

cyimagelab::ModelStore models(cache_directory);
(void)models.install(artifact, cyimagelab::native_https_fetcher());

cyimagelab::OnnxImageAnalyzerOptions model;
model.id = "synthetic-detector";
model.model = artifact;
model.runtime_library = onnxruntime_library_path;
model.input = input_configuration;
engine.add_analyzer(cyimagelab::make_onnx_image_analyzer(std::move(model)));

cyimagelab::AnalysisOptions analysis;
analysis.tasks = {cyimagelab::Task::synthetic};
analysis.models = &models;
const auto report = engine.analyze(image, analysis);
~~~

Pour activer ONNX, configurer CYIMAGELAB_WITH_ONNX=ON et CYIMAGELAB_ONNX_INCLUDE_DIR vers le répertoire contenant onnxruntime_c_api.h. Au lancement, fournir la bibliothèque partagée ONNX Runtime compatible avec la version de ces en-têtes. Le téléchargement natif Windows utilise WinHTTP. Pour utiliser libcurl, configurer CYIMAGELAB_WITH_CURL=ON et CYIMAGELAB_CURL_INCLUDE_DIR, puis appeler make_curl_fetcher avec une bibliothèque partagée libcurl 7.85 ou supérieure et son fichier d’autorités de certification si nécessaire. L’application peut aussi fournir son ModelFetcher.

L’adaptateur d’image accepte un fichier ONNX autonome, un tenseur RGB float en NCHW ou NHWC et une sortie float. Il expose un score brut ou un plan de masque à la résolution du modèle. Le modèle et sa configuration déterminent la normalisation, les dimensions, la sortie et l’interprétation. Pour les graphes multi-entrées ou le prétraitement spécifique, utiliser run_onnx ou un ModelInference fourni à make_model_analyzer. Les checkpoints PyTorch de recherche nécessitent un export ONNX compatible ou leur propre moteur d’inférence.

## Description, annotations et détecteurs locaux

L’en-tête cyimagelab/vision.hpp expose les descriptions, boîtes, points, polygones et masques. Utiliser run_vision pour une requête interactive ou make_vision_analyzer pour les rapports du moteur. Les coordonnées se rapportent à la frame décodée. Les masques SAM 2 sont encodés par longueurs alternées de fond et de premier plan, ligne par ligne, à la résolution de cette frame. CyUI peut afficher ces résultats en appliquant sa transformation d’affichage.

| Profil téléchargeable | Fonction |
| --- | --- |
| florence-2-base | Description détaillée, détection générale, OCR localisé, localisation ou segmentation guidée par une phrase |
| qwen2.5-vl-7b et qwen2.5-vl-32b | Description et localisation par requête. Les boîtes et points produits dans le repère du modèle sont ramenés à la résolution décodée |
| sam2.1-tiny | Segmentation à partir de boîtes fournies par l’application ou issues de Florence-2 ou Qwen |
| dda | ViT-L/14 DINOv2 avec les poids LoRA du checkpoint officiel et un recadrage central de 336 pixels |
| univfd | CLIP ViT-L/14 et tête officielle UniversalFakeDetect, avec le prétraitement d’évaluation d’UnivFD |
| catnet-v2 | Carte de localisation de retouches à partir du raster et des coefficients DCT originaux d’un JPEG |
| wam-mit | Localisation de filigranes Watermark Anything et lecture de messages de 32 bits |
| safire | Partition d’une image en groupes de pixels associés à des sources candidates |

Le catalogue models/vision-catalog.json fixe les révisions et les SHA-256. Télécharger uniquement les profils utilisés avec ModelStore::install, fichier par fichier. Les poids de Florence-2 et SAM 2.1 Tiny représentent respectivement environ 463 et 156 Mo. Les profils Qwen non quantifiés représentent environ 17 et 66 Go de poids, en plus de la mémoire nécessaire à l’inférence. L’installation CMake fournit le catalogue et le script workers/local_models.py sous share/CyImageLab.

Le processus local utilise Python 3.11+, PyTorch 2.6+ pour la lecture tensorielle des checkpoints, Transformers 5.15, Pillow et NumPy. CAT-Net, WAM et SAFIRE s’exécutent avec PyTorch, Pillow et NumPy. Préparer ces dépendances dans un environnement Python externe à la bibliothèque. Fournir le chemin absolu du Python de cet environnement et du script. Le script lit les poids vérifiés localement et reçoit le raster de la frame choisie, accompagné des coefficients JPEG originaux pour CAT-Net. Chaque appel charge le modèle sélectionné. Utiliser le mode cuda pour un profil adapté à la mémoire GPU disponible. Le temps maximal du processus est configurable.

~~~cpp
#include <cyimagelab/vision.hpp>

// Charger le catalogue avec load_model_catalog et choisir un profil par ID.
cyimagelab::LocalModelRuntime runtime{
    python_path, worker_path, cyimagelab::native_process_runner(), "cpu"
};
for (const auto& artifact : florence_profile.artifacts) {
    (void)models.install(artifact, fetcher);
}
cyimagelab::VisionRequest request;
request.read_text = true;
engine.add_analyzer(cyimagelab::make_vision_analyzer(florence_profile, runtime, request));

cyimagelab::AnalysisOptions analysis;
analysis.models = &models;
analysis.tasks = {cyimagelab::Task::vision, cyimagelab::Task::forensic};
const auto report = engine.analyze(image, analysis);
~~~

Pour raffiner les boîtes avec SAM 2, installer aussi le profil sam2.1-tiny et le passer en quatrième argument à make_vision_analyzer. Pour segmenter une zone désignée par l’utilisateur, appeler run_vision sur le profil SAM avec une liste de BoxPrompt.

## Analyse forensique avancée

L’en-tête cyimagelab/forensic.hpp expose le spectre FFT logarithmique et les pics du recadrage analysé, les mesures sur la grille de blocs de huit pixels, les autocorrélations d’énergie des différences secondes et les cartes de balayage des qualités JPEG. Le constructeur Engine accepte AdvancedForensicOptions pour ajuster la taille de FFT, les qualités et le plafond de pixels du balayage. Les cartes indiquent où le signal change. Compression, motifs réguliers et redimensionnements ordinaires peuvent produire des signatures similaires.

| Analyse | API et résultats |
| --- | --- |
| Recalage d’une image de référence | `compare_aligned` estime le déplacement, la rotation et l’échelle par correspondances SIFT. Demander `RegistrationOptions::allow_affine` pour autoriser une transformation affine complète. Le résultat contient la matrice référence vers image, le nombre de correspondances, l’erreur de recalage, la luminance recalée, la zone commune et une carte d’écart. L’écart moyenne les différences absolues entre canaux compatibles et utilise la luminance pour les autres paires. |
| Copier-coller avec rotation ou changement d’échelle | `find_transformed_clones` renvoie les paires de régions, leurs points correspondants et la transformation. Les régions couvrent les points détectés. Les motifs répétés et les surfaces pauvres en détails limitent l’interprétation. |
| JPEG recompressé | `read_jpeg_coefficients` lit les coefficients et les tables de quantification par composante. `analyze_double_jpeg` renvoie des cartes par tuile et les hypothèses de quantification antérieure sur la grille courante ou sur une grille décalée. Le modèle cherche surtout une première quantification plus grossière que la dernière, à partir de tables de type IJG. Le score mesure la compatibilité avec cette hypothèse. |
| Localisation par CAT‑Net v2 | `make_catnet_analyzer` produit une carte de scores à la dimension du JPEG. Le traitement utilise des tuiles alignées sur la grille DCT, avec recouvrement configurable. Il accepte la première frame JPEG jusqu’à 4 194 304 pixels. Le score du modèle dépend des caractéristiques de l’image et de la chaîne de compression. |
| Empreinte de capteur par PCE | `estimate_camera_fingerprint` enrôle des photos d’un appareil et `match_camera_pce` tente de retrouver son empreinte dans un carré central. Le résultat indique le PCE signé, la corrélation, le déplacement et l’échelle retenue. `make_pce_camera_analyzer` les exporte dans le rapport. |
| Stéganalyse JPEG DCTR | `extract_dctr` fournit 8 000 caractéristiques. `fit_dctr_detector` ajuste un classifieur à partir d’exemples JPEG ordinaires et stéganographiés. `dctr_detector_json` et `load_dctr_detector` échangent le profil. `make_jpeg_steganalysis_analyzer` calcule le score d’un JPEG avec ce profil. |

Activer `CYIMAGELAB_WITH_OPENCV=ON` avec OpenCV 4.4+ et `CYIMAGELAB_WITH_JPEG=ON` avec libjpeg-turbo ou une libjpeg compatible. Le moteur enregistre automatiquement le recalage et le clonage sous `Task::manipulation`, et la double compression sous `Task::forensic`. Fournir `AnalysisOptions::reference` pour demander le recalage. Le constructeur `Engine(AdvancedForensicOptions, RegistrationOptions)` permet d’ajuster les paramètres. Les deux modules géométriques travaillent sur les pixels d’un décodeur pris en charge. Les coefficients originaux, CAT‑Net et le DCTR concernent le JPEG.

Pour utiliser CAT‑Net, choisir `catnet-v2` dans le catalogue, installer son checkpoint vérifié avec `ModelStore::install`, puis ajouter `make_catnet_analyzer(catnet_profile, runtime)` au moteur. Fournir le cache dans `AnalysisOptions::models` et sélectionner `Task::manipulation`. Le téléchargement de 916 Mo est séparé de l’installation C++.

Pour enrôler une caméra, utiliser plusieurs clichés peu texturés et correctement exposés, avec les mêmes dimensions et la même géométrie d’acquisition. `PceOptions::query_to_reference_scales` exprime le facteur de redimensionnement de la requête vers le repère de l’empreinte. Les décalages positifs vont à droite et vers le bas par rapport au centrage. La taille du carré et le rayon de recherche déterminent le coût de calcul. Évaluer le seuil de PCE sur des images réservées et sur d’autres appareils du même modèle. Les scènes fortement texturées, la compression et les changements de traitement peuvent affaiblir le signal.

Pour le DCTR, utiliser un pas identique entre entraînement et évaluation, des exemples appariés par encodeur et qualité JPEG, et des images sources distinctes pour l’évaluation. L’analyse requiert un profil entraîné par l’application. Le score renseigne sur les familles de stéganographie représentées dans ce corpus. La lecture d’une charge utile requiert une méthode d’extraction adaptée.

Enregistrer DDA et UnivFD via make_synthetic_detector pour les faire figurer dans le même rapport que les modules forensiques, EXIF et C2PA. Les deux scores sont des sorties de classifieurs non calibrées. Le rapport C2PA expose l’état de validation et les types de source déclarés par le manifeste actif. Les EXIF et IPTC sont des métadonnées éditables. L’interprétation de l’ensemble dépend du corpus, des transformations subies et de la provenance vérifiable.

## Aperçus, recherche locale et traces du capteur

| Analyse | API |
| --- | --- |
| Aperçus embarqués | `read_embedded_previews` extrait les miniatures, aperçus RAW et images MPF qu’ExifTool sait lire. Chaque entrée conserve les octets d’origine de l’aperçu. `read_heif_images` recense et décode les miniatures, images auxiliaires et images secondaires des conteneurs HEIF et AVIF selon les codecs du runtime. `compare_embedded_preview` renvoie un écart de luminance sur une grille commune après correction d’orientation par l’application. |
| Recherche inversée locale | `VisualIndex::add` indexe un raster et son identifiant. `VisualIndex::search` renvoie les voisins et leur distance PDQ. Avec `index_local_features` et OpenCV, le moteur indexe aussi des descripteurs SIFT et peut retrouver des recadrages même lorsque la distance PDQ est élevée. |
| Dématriçage Bayer | `analyze_bayer_consistency` mesure par tuile la phase paire ou impaire des échantillons verts et la quantité de signal utilisable. Une phase incohérente peut résulter d’un montage ou d’un traitement qui modifie la grille, comme un redimensionnement. |
| RAW natif | `read_raw_sensor` expose les échantillons entiers de la mosaïque, les marges, la zone active, la matrice CFA, les niveaux noir et blanc, le modèle de caméra et l’aperçu sur demande. Les valeurs restent en coordonnées capteur et dans leur plage native. Pour un enrôlement PRNU, sélectionner la même géométrie de photosites et normaliser selon les niveaux noir et blanc avant de former les références. |
| Aberrations chromatiques | `analyze_chromatic_consistency` estime les décalages rouge et bleu par rapport au vert. Il fournit le résidu d’un modèle radial et une carte de support qui aide à écarter les tuiles insuffisamment texturées. |

Les cartes Bayer et chromatiques sont calculées directement en C++20. `make_sensor_consistency_analyzer` les ajoute à `Task::forensic`. Une rotation, un changement d’échelle, la recompression ou la correction optique peuvent modifier ces signaux.

Activer `CYIMAGELAB_WITH_LIBRAW` et renseigner `CYIMAGELAB_LIBRAW_INCLUDE_DIR` pour la mosaïque native. Fournir au lancement une bibliothèque partagée LibRaw compatible avec la version majeure et mineure des en-têtes. Pour les éléments HEIF/AVIF, activer `CYIMAGELAB_WITH_LIBHEIF`, renseigner `CYIMAGELAB_LIBHEIF_INCLUDE_DIR` et fournir un libheif partagé avec les codecs voulus. Les fabriques `make_raw_sensor_analyzer`, `make_embedded_previews_analyzer` et `make_heif_images_analyzer` ajoutent ces analyses à `Task::forensic`.

## Filigranes WAM et montages multisources SAFIRE

Les profils `wam-mit` et `safire` se téléchargent séparément via `ModelStore::install` comme CAT-Net. L’installation CMake fournit le code d’inférence et le catalogue avec la taille et le SHA-256 de chaque checkpoint. Les poids WAM MIT font environ 378 Mo et les poids SAFIRE CC BY 4.0 environ 421 Mo.

~~~cpp
#include <cyimagelab/vision.hpp>

// Charger les profils à partir du catalogue installé.
for (const auto& artifact : wam_profile.artifacts) (void)models.install(artifact, fetcher);
for (const auto& artifact : safire_profile.artifacts) (void)models.install(artifact, fetcher);

engine.add_analyzer(cyimagelab::make_wam_analyzer(wam_profile, runtime));
engine.add_analyzer(cyimagelab::make_safire_analyzer(safire_profile, runtime));
cyimagelab::AnalysisOptions analysis;
analysis.tasks = {cyimagelab::Task::hidden_data, cyimagelab::Task::manipulation};
analysis.models = &models;
const auto report = engine.analyze(image, analysis);
~~~

`run_wam` et `run_safire` donnent aussi accès aux résultats typés. WAM renvoie les scores, les labels, les boîtes et les messages des filigranes compatibles. Les messages décodés sont des bits à interpréter selon la convention de l’émetteur. SAFIRE utilise une grille de points et un regroupement par similarité cosinus. Les labels indiquent des sources candidates et la confiance est relative entre groupes proposés. La grille de 8 × 8 par défaut peut être augmentée jusqu’à 16 × 16. Les deux modules acceptent jusqu’à 4 194 304 pixels par frame et produisent des cartes dans le repère du raster décodé.

## Analyses GPU HLSL et GLSL

Configurer CMake avec `CYIMAGELAB_WITH_VULKAN=ON` et un SDK Vulkan. Fournir un pilote Vulkan et le chemin d’un exécutable `glslang` ou `glslangValidator` compilé avec le support HLSL. À l’exécution, `compile_compute_shader` compile la source en SPIR-V 1.0. `GpuDevice::create_program` accepte également un module SPIR-V 1.0 déjà compilé. L’API utilise le `ProcessRunner` natif sous Windows ou un runner fourni par l’application sur les autres plateformes.

Les quatre fonctions de `GpuForensics` calculent sur la carte graphique le résidu de bruit, les différences absolues moyennes par pixel, les statistiques de luminance par tuile et la carte ELA. Les statistiques contiennent la moyenne, la variance de population, le minimum et le maximum. Les tuiles en bord d’image utilisent leurs pixels disponibles. La comparaison attend deux rasters de mêmes dimensions et au même agencement de canaux. Pour l’ELA, le codec JPEG partagé avec l’implémentation CPU effectue la recompression. Le GPU calcule l’écart entre les deux rasters.

~~~cpp
#include <cyimagelab/gpu.hpp>

const cyimagelab::ShaderCompiler compiler{glslang_path, cyimagelab::native_process_runner()};
const auto device = cyimagelab::make_vulkan_gpu();
const auto gpu = std::make_shared<cyimagelab::GpuForensics>(
    device, compiler, cyimagelab::ShaderLanguage::hlsl);
const auto noise = gpu->noise(pixels);

engine.add_analyzer(cyimagelab::make_gpu_forensic_analyzer(gpu, {.tile_side = 64, .jpeg_quality = 90}));
cyimagelab::AnalysisOptions options;
options.tasks = {cyimagelab::Task::manipulation};
options.reference = &reference_image;
const auto report = engine.analyze(image, options);
~~~

Utiliser `ShaderLanguage::glsl` pour le noyau GLSL. L’enregistrement dans `Engine` ajoute les cartes GPU et l’identification du périphérique au rapport. Les appels directs à `GpuForensics` exécutent la mesure GPU demandée. Le périphérique utilise une file de calcul Vulkan, sans contexte graphique ni fenêtre. `VulkanGpuOptions` permet de choisir un périphérique par index et de fixer le budget des buffers d’un calcul.

Pour ajouter un shader, exposer `main` comme point d’entrée de calcul. Le set 0 contient deux buffers de floats en lecture aux bindings 0 et 1 et le buffer de sortie au binding 2. Les constantes de poussée contiennent deux vecteurs de quatre entiers non signés, soit 32 octets. Le client de `dispatch` fournit le nombre de groupes, les tailles des buffers et les constantes du shader. Le shader doit borner les accès en fonction de ces tailles. Les entrées facultatives vides sont liées à un buffer d’un float initialisé à zéro. Le buffer de sortie est initialisé à zéro. Les appels sont synchrones et renvoient les floats dans l’ordre du buffer de sortie.

## Plugins d’analyse natifs

`plugin_abi.h` définit l’ABI C v1. Un module partagé compilé pour l’architecture du processus définit `CYIL_BUILD_PLUGIN` et exporte `cyimagelab_get_plugin_v1`. Son descripteur fournit un identifiant et un ou plusieurs analyseurs. Chaque analyseur reçoit les octets d’origine et peut déclarer qu’il utilise les pixels décodés de l’image, de la référence, ou des deux. Les réponses fournissent des champs, des constats, des cartes et un diagnostic. Voir `tests/plugin_fixture.cpp` pour un exemple de descripteur et de callback.

~~~cpp
#include <cyimagelab/plugins.hpp>

const auto candidates = cyimagelab::discover_plugins(plugin_directory);
const auto plugin = cyimagelab::load_plugin(selected_module_path);
cyimagelab::register_plugin(engine, plugin);
~~~

`discover_plugins` liste les bibliothèques du dossier. Le chargement est explicite et le module s’exécute dans le processus de l’application. L’enregistrement valide tous les identifiants avant de modifier le moteur. Tant qu’un analyseur installé référence son module, celui-ci reste chargé. Les pointeurs reçus par le plugin sont empruntés pour la durée du callback. Les données envoyées au writer sont copiées dans le rapport. Les callbacks d’un chargement sont sérialisés et doivent se terminer avant de rendre la main. Les limites de `PluginOptions` s’appliquent aux données renvoyées.

Voir [LICENSE](LICENSE) et [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
