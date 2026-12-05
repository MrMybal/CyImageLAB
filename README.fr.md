<table width="100%">
  <tr>
    <td width="300" align="left" valign="top">
      <a href="Documentation/Documentation.html#/fr/overview">Manuel</a><br>
      <a href="https://github.com/MrMybal/CyImageLAB">Dépôt</a><br><br>
      <a href="README.md">English</a> · <a href="README.fr.md">Français</a>
    </td>
    <td width="400" align="center" valign="middle"><strong>Analyse forensique d’images</strong></td>
    <td width="300" align="right" valign="top">
      <p><sub>Licence de l’application et de la bibliothèque</sub><br><a href="LICENSE"><strong>MIT</strong></a></p>
      <p><sub>Version source</sub><br><a href="VERSION.fr.md"><strong>0.2.2</strong></a><br>Mise à jour de l’atelier</p>
      <p><sub>Applications de bureau</sub><br>Windows x64 · Linux x64</p>
    </td>
  </tr>
</table>

# CyImageLab

CyImageLab fournit un moteur C++20 d’analyse forensique d’images et un atelier Windows/Linux. Examinez les octets et pixels d’origine, lancez vos propres mesures et exportez des rapports structurés. Intégrez le moteur dans une autre application ou ajoutez les panneaux CyUI facultatifs.

[![CyImageLab examine un bloc texte d’origine dans un fichier PNG](.CyDocBuild/assets/png-structure.png)](.CyDocBuild/assets/png-structure.png)

*Octets d’origine d’un PNG de démonstration, affichés dans une ancienne disposition de l’atelier.*

## Fonctionnalités

- Explorer les blocs PNG, JPEG, WebP et GIF et exporter des plages d’octets du fichier d’origine. Des adaptateurs de décodage étendent la liste des formats lisibles.
- Examiner la recompression JPEG, le bruit, les blocs répétés, les fréquences, les écarts entre pixels et les plans de bits. Afficher les cartes à côté de l’image ou en superposition avec une opacité réglable.
- Lire la provenance, les métadonnées, le texte et les codes-barres avec les composants facultatifs correspondants. Les scores et les cartes orientent l’enquête. Le rapport conserve les constats et diagnostics de chaque analyse.
- Décrire une frame et localiser des objets visibles via des modèles locaux ou le dialogue **Vision IA**. L’application de bureau utilise CyToolsCore pour les requêtes aux fournisseurs et son serveur MCP local.

Les [notes de version](VERSION.fr.md) décrivent les limites de cette version. Ouvrez `Documentation/Documentation.html` depuis le dépôt local pour consulter le [manuel hors ligne en français](Documentation/Documentation.html#/fr/overview). Dans l’application, choisissez **Aide → Manuel utilisateur** ou appuyez sur **F1**.

- [Première analyse et résultats attendus](Documentation/Documentation.html#/fr/overview/first-analysis)
- [Comparer les images et examiner les détails](Documentation/Documentation.html#/fr/investigation/compare-reference)
- [Conserver une enquête et choisir un export](Documentation/Documentation.html#/fr/case-reports/exports)
- [Résoudre un problème](Documentation/Documentation.html#/fr/troubleshooting)

Le manuel complet anglais et français utilise CyDoc 0.2.0 et s’ouvre directement depuis les fichiers locaux. Distribuez le dossier `Documentation` entier avec l’application.

---

## Installation et compilation

L’installateur conserve le nom `CyImageLab`. Windows propose `%LOCALAPPDATA%/Programs/CyImageLab` et le RUN Linux `~/.local/opt/CyImageLab`. Le setup permet un autre emplacement dédié et accessible en écriture. Les installations existantes conservent leur chemin enregistré. Consultez les [emplacements d’installation](Documentation/Documentation.html#/fr/troubleshooting/install-location) ; le DEB utilise son emplacement fixe de paquet.

Téléchargez la [release 0.2.2](https://github.com/MrMybal/CyImageLAB/releases/tag/v0.2.2). Linux propose aussi un `.deb`, à installer avec `sudo apt install ./CyImageLab-0.2.2-linux-x64.deb`. CyInstaller utilise le mode GitHub HTTPS/SHA-256 sans signature de l’éditeur. Les mises à jour en ligne nécessitent des fichiers de release lisibles sans authentification. Pour un dépôt privé, téléchargez manuellement l’installateur hors ligne ou le portable complet avec une connexion GitHub. Les installations 0.1.0 Ed25519 doivent suivre la [migration hors ligne](Documentation/Documentation.html#/fr/troubleshooting/update-migration).

Windows x64 : lancez `CyImageLab-0.2.2-win-x64-setup.exe`, ou extrayez `CyImageLab-0.2.2-win-x64-portable.zip` puis ouvrez `bin/CyImageLab.exe`.

Linux x64 : rendez `CyImageLab-0.2.2-linux-x64-setup.run` exécutable et lancez-le, ou extrayez `CyImageLab-0.2.2-linux-x64-portable.zip` puis ouvrez `bin/CyImageLab`. Cette compilation cible Ubuntu 24.04 ou un système compatible avec glibc 2.39+, SDL2, OpenGL, le chargeur Vulkan, Zenity et libcurl. Un environnement Python privé est inclus ; le README du paquet liste ses dépendances système. Les copies portables conservent les réglages et le cache dans `UserData` ; leur `CyInstallerUpdate` intégré gère les mises à jour de cette copie.

Compilez la bibliothèque avec un compilateur C++20 et CMake 3.21 ou ultérieur. Sous Windows, exécutez ces commandes depuis un terminal développeur Visual Studio avec Ninja.

```sh
cmake -S . -B out/build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build out/build
ctest --test-dir out/build --output-on-failure
cmake --install out/build --prefix out/install
```

Indiquez le dossier d’installation dans `CMAKE_PREFIX_PATH` du projet consommateur. Utilisez `CyImageLab::CyImageLab` avec `find_package` ou `add_subdirectory`.

```cmake
find_package(CyImageLab CONFIG REQUIRED)
target_link_libraries(my_app PRIVATE CyImageLab::CyImageLab)
```

- [Compiler l’atelier Windows et configurer MCP](app/README.md)
- [Compiler l’atelier Linux](app/README.md#compiler-sous-linux)
- [Installer ou empaqueter l’atelier Windows avec CyInstaller](app/README.md#installation-windows-avec-cyinstaller)
- [Intégrer les panneaux CyUI](ui/README.md)
- [Référence détaillée de la bibliothèque](LIBRARY.fr.md)

---

## Licence

CyImageLab est distribué sous [licence MIT](LICENSE). Les poids des modèles se téléchargent séparément selon leurs propres conditions. Consultez les [notices complètes des composants et modèles](THIRD_PARTY_NOTICES.md).

| Composant | Licence | Utilisation |
| --- | --- | --- |
| stb et PicoSHA2 | [MIT](third_party/stb/LICENSE) · [MIT](third_party/picosha2/LICENSE) | Décodage et empreintes intégrés |
| JSON for Modern C++ | [MIT](third_party/json/LICENSE.MIT) | Rapports structurés et configuration |
| Meta PDQ | [BSD 3-Clause](third_party/threatexchange/LICENSE) | Hachage perceptuel d’image |
| CyUI et CyToolsCore | [Notices des dépendances](THIRD_PARTY_NOTICES.md) | Interface facultative, fournisseurs et MCP |
| CyDoc | [MIT](Documentation/DocData/CyDoc-LICENSE.txt) | Lecteur du manuel hors ligne |
