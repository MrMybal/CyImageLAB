# CyImageLab 0.2.2

Mise à jour de l’atelier Windows x64 et Linux x64, du moteur C++20 et des panneaux CyUI intégrables. Consulter le [journal des versions](CHANGELOG.md) pour cette livraison et les précédentes.

## Contenu

- CyMCPSDK 0.8.0 avec Code Mode embarqué et index documentaire à la demande activés par défaut ; grep natif paginé des résultats.
- Inspection de la structure et des plages d’octets, outils forensiques manuels, superposition des cartes et rapports JSON.
- Catalogue de modèles pour la vision locale, l’analyse d’images de synthèse, de régions et de filigranes, avec téléchargements séparés et vérifiés.
- Fournisseurs de vision via CyToolsCore `0.14.1+vision.2`, annotations dans CyUI et analyses locales via MCP.
- Manuel CyDoc hors ligne en anglais et en français, accessible depuis l’atelier.
- Atelier Linux natif avec SDL2/OpenGL, outils locaux, exports d’images, fournisseurs de vision et MCP.
- Inspection des fichiers avec CyUI 1.3.0 et modèles locaux partagés via CyModelHub.
- Installateurs hors ligne et copies portables autonomes Windows/Linux ; réglages et cache portables conservés dans `UserData`.
- Navigation, tutoriels, schémas accessibles et dépannage CyDoc 0.2.0 dans les deux langues.

## Limites

Les formats facultatifs, les mesures GPU, les profils de modèles et les outils externes dépendent de la compilation et du déploiement. Les signaux forensiques demandent une interprétation. Les paquets Linux ciblent Ubuntu 24.04 / glibc 2.39+ en x64 et demandent SDL2, OpenGL, le chargeur Vulkan, Zenity et libcurl ; les bibliothèques système de l’environnement Python privé inclus sont listées dans le README du paquet. Windows conserve ses adaptateurs de codecs natifs. Les poids des modèles et CyModelHub s’installent séparément. Signalez les problèmes reproductibles dans le [suivi des problèmes](https://github.com/MrMybal/CyImageLAB/issues) avec la version, les étapes et, si possible, un exemple partageable.

CyInstaller 0.1.1 est épinglé dans `.cyinstaller/engine.lock.json`. Les releases utilisent le mode GitHub HTTPS/SHA-256 explicite sans signature de l’éditeur, avec EXE Windows, RUN/DEB Linux et les deux archives portables. Le dépôt privé limite les mises à jour en ligne aux assets accessibles sans authentification. Les installations Ed25519 existantes passent par une désinstallation standard conservant les données puis le nouvel installateur hors ligne.
