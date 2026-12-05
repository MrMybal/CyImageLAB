# Changelog

## [0.2.2] - 2026-12-05
<!-- cyinstaller: severity=recommended -->

- CyMCPSDK 0.8.0 : découverte différée, catégories et schémas à la demande, grep natif paginé sur résultats conservés.
- Code Mode JavaScript embarqué facultatif, index documentaire et ressources textuelles différées, instrumentation CyInsight partagée.
- Compatibilité MCP directe conservée, exemples et manuel bilingue actualisés, tests de passerelle et d’analyse étendus.
- Code Mode et index documentaire activés par défaut pour MCP ; lecture des documents uniquement à la demande et désactivation explicite disponible.

## [0.2.1] - 2026-11-28
<!-- cyinstaller: severity=recommended -->

### Changed

- Paquetage 0.2.1 corrigé le 2026-11-29 : choix explicite du dossier d’installation, emplacements habituels conservés et binaires applicatifs inchangés.

- Moteur CyInstaller actualisé, mode GitHub HTTPS/SHA-256 explicite sans clé et paquets Windows/Linux cohérents.
- Installateur Debian avec dépendances système, sans dépôt APT éditeur.
- Procédure de migration hors ligne depuis les anciennes installations Ed25519, en conservant les données.
- Documentation bilingue et liens de téléchargement actualisés.

## [0.2.0] - 2026-11-28
<!-- cyinstaller: severity=recommended -->

### Added

- Application graphique Linux x64 avec SDL2/OpenGL, dialogues de fichiers, worker local et serveur MCP.
- Installateurs hors ligne et archives portables Windows/Linux avec mises à jour propres à chaque copie.
- Exécution native des outils externes sous Linux avec échanges binaires, annulation, délais et limites de sortie.

### Changed

- Intégration de CyUI 1.3.0 et exploration hexadécimale de la structure des fichiers.
- Modèles locaux partagés via CyModelHub, avec vérification des fichiers et conservation de l’ancien cache.
- Manuel CyDoc 0.2.0 complet en anglais et français, tutoriels, dépannage, schémas et parcours d’investigation.
- Réglages et caches des éditions portables conservés dans leur dossier `UserData`.

### Fixed

- Génération du runtime CyToolsCore : le correctif de vision est appliqué et vérifié dans une copie isolée.

## [0.1.0] - 2026-11-26
<!-- cyinstaller: severity=recommended -->

### Added

- Atelier Windows x64, bibliothèque C++20 et panneaux CyUI intégrables.
- Analyse de la structure des fichiers, outils forensiques manuels, superposition des cartes, dossiers d’enquête et rapports HTML et JSON.
- Description et annotations d’images via CyToolsCore, analyse locale via MCP et téléchargement séparé des modèles.
- Installateur CyInstaller hors ligne pour Windows x64 et raccourci dans le menu Démarrer.
- Recherche manuelle des mises à jour depuis le menu Aide des installations gérées.
- Confirmation du démarrage après une mise à jour et prise en charge de la restauration CyInstaller.
