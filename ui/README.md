# Interface CyImageLab pour CyUI

`CyImageLab::UI` est un module C++20 à intégrer dans l’interface d’une application. Il fournit un espace d’analyse complet et deux composants utilisables seuls, la visionneuse et le navigateur de rapports. Le moteur `CyImageLab::CyImageLab` se configure et se compile indépendamment de cette cible.

Consulter aussi le [manuel français](../Documentation/Documentation.html#/fr/forensics/maps), le [manuel anglais](../Documentation/Documentation.html#/en/forensics/maps) et le [parcours de comparaison](../Documentation/Documentation.html#/fr/investigation/compare-reference) pour le fonctionnement de la visionneuse. L’[intégration C++ et MCP](../Documentation/Documentation.html#/fr/integration/library) reste distincte de l’utilisation des outils.

## Intégrer le module

Dans le CMake de l’application, configurer CyUI avec le module `Canvas` et la cible Dear ImGui employée par le moteur de rendu de l’application. Le module accepte aussi la copie d’ImGui intégrée à CyUI lorsqu’aucune cible ImGui n’est fournie.

~~~cmake
find_package(CyImageLab 0.2.1 CONFIG REQUIRED)

set(CYUI_IMGUI_TARGET my_app_imgui)
set(CYUI_MODULES Canvas)
set(CYUI_BUILD_AUDIO OFF)
set(CYUI_BUILD_GALLERY OFF)
set(CYUI_BUILD_DEMO OFF)
add_subdirectory("external/CyUI" cyui)

add_subdirectory(external/CyImageLab/ui cyimagelab-ui)
target_link_libraries(my_app PRIVATE CyImageLab::UI)
~~~

Si le moteur est compilé depuis les sources, remplacer `find_package` par l’ajout du dossier racine de CyImageLab avant l’ajout de `ui/`. Si l’application utilise déjà CyUI, ajouter `Canvas` à ses modules et réutiliser cette cible. Quand CyUI n’est pas encore configuré, `CYIMAGELAB_CYUI_SOURCE_DIR` peut désigner le dossier CyUI à intégrer.

Le module peut aussi être vérifié depuis son propre dossier avec un paquet moteur installé.

~~~sh
cmake -S ui -B out/ui -DCMAKE_PREFIX_PATH=out/install -DCYIMAGELAB_CYUI_SOURCE_DIR=external/CyUI -DCYIMAGELAB_UI_BUILD_TESTS=ON
cmake --build out/ui
ctest --test-dir out/ui --output-on-failure
~~~

## Afficher un espace d’analyse

Créer le contexte Dear ImGui et initialiser son moteur de rendu dans l’application, puis configurer CyUI. L’interface est bilingue. L’anglais est la valeur par défaut et le français utilise le réglage de langue du contexte.

~~~cpp
#include <cyimagelab/ui/workspace.hpp>

// Une fois, après la création du contexte de l'application.
cyui::apply();
cyui::loadFonts();
cyimagelab::ui::register_translations();
cyui::setLocale("fr");

// Conserver cet état aussi longtemps que le panneau est ouvert.
cyimagelab::ui::WorkspaceState state;
~~~

Préparer la texture une fois après chaque décodage. `make_image_preview` produit un aperçu RGBA8 et conserve le canal alpha. L’application peut fournir sa propre texture, avec sa conversion colorimétrique et ses coordonnées UV. Garder une taille logique égale au raster dans `ImageView`, même si la texture a été réduite à l’envoi. Les échantillons `Pixels` sont facultatifs et servent à afficher les valeurs du pixel sous le pointeur avec Alt.

~~~cpp
// À la réception d’une nouvelle image décodée.
const auto rgba = cyimagelab::ui::make_image_preview(pixels);
const ImTextureID texture = renderer_upload_rgba(rgba.width, rgba.height, rgba.rgba);

// À chaque frame, à l’intérieur d’une fenêtre ImGui.
cyimagelab::ui::WorkspaceInput input;
input.viewer.image = {{texture, int(pixels.width), int(pixels.height)},
                      &pixels, image.name(), image_revision};
input.report = latest_report;
input.report_revision = report_revision;
input.can_analyze = true;
input.running = job_running;

const auto actions = cyimagelab::ui::draw_workspace("forensics", state, input);
if (actions.open_image) request_image_picker();
if (actions.open_reference) request_reference_picker();
if (actions.clear_reference) clear_reference();
if (actions.analyze) enqueue_analysis(*actions.analyze);
if (actions.export_report) request_report_export();
~~~

Renseigner `input.viewer.reference` avec la texture et les dimensions de la seconde image. L’application transmet l’image et la référence au moteur via `AnalysisOptions`, puis livre au panneau un rapport correspondant à la frame affichée. Incrémenter la révision à chaque remplacement d’image ou de rapport, y compris si le stockage est réutilisé. Garder les données en lecture seule pendant le dessin et les textures vivantes jusqu’à la fin du rendu de la frame.

Les demandes d’ouverture, d’analyse et d’export sont des actions retournées à l’application. Celle-ci gère les dialogues, les tâches de fond, le téléchargement des modèles, les plugins et la sérialisation du rapport. Pour monter les panneaux dans une disposition existante, utiliser `draw_viewer` et `draw_report_browser` séparément. `selected_report_items` permet de relier leur sélection.

## Lire les cartes

La visionneuse affiche chaque carte seule ou en superposition sur l’image, avec une opacité réglable. Les cartes spatiales suivent la grille de pixels ou de tuiles de l’analyseur. Les tuiles de bord sont coupées aux dimensions de l’image. Le spectre et les cartes sans coordonnées image utilisent une superposition de comparaison explicitement signalée. Pour une sortie personnalisée, l’hôte peut indiquer la région d’image et, si nécessaire, la taille de tuile dans `MapView`. Le survol indique la cellule et la valeur d’origine, même quand la carte est échantillonnée pour le dessin.

La molette zoome autour du pointeur. Le bouton du milieu déplace la vue et le double-clic ajuste l’image à la fenêtre. Sélectionner un constat ou une annotation dans le rapport pour afficher sa position. Les boîtes, points, contours et masques d’annotation affichés sont rattachés aux dimensions de la frame sélectionnée.
