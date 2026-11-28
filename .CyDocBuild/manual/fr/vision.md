---
id: vision
title: Vision et réglage des modèles
description: Choisir un fournisseur de vision, afficher les annotations et régler les modèles locaux facultatifs.
section: Espace de travail
parent: overview
order: 4
previous: case-reports#exports
next: troubleshooting
sourceRevision: 3
---

## Envoyer un aperçu {#send-a-preview}

1. Ouvrez une image et choisissez **Vision IA** (Ctrl+I) dans le menu **Analyse**.
2. Sélectionnez un fournisseur. Saisissez l’identifiant exact du modèle et vérifiez l’adresse du service. Pour une adresse personnalisée, indiquez explicitement le nom de la variable de clé API si nécessaire. Définissez sa valeur dans l’environnement avant de lancer l’application.
3. Saisissez une question facultative et choisissez **Envoyer l’aperçu**. Le service sélectionné reçoit un aperçu PNG de la frame décodée et la consigne. HTTP est disponible en boucle locale. Les services distants utilisent HTTPS.
4. Lisez la description dans le résultat de vision et sélectionnez une annotation pour la situer sur la frame. Le modèle estime les cadres. Consultez le rapport forensique pour les indices de provenance et de modification.

CyToolsCore fournit le catalogue des fournisseurs et exécute la requête. Le dialogue prend en charge les services compatibles Chat Completions, Ollama, OpenAI, Anthropic, OpenRouter, LM Studio et llama.cpp.

## Régler les modèles d’analyse locaux {#local-models}

1. Ouvrez **Réglages → Modèles** (Ctrl+,). Choisissez l’exécutable Python et un périphérique comme `cpu` ou `cuda:0`. L’environnement Python choisi doit contenir les dépendances du profil.
2. Choisissez **Actualiser le catalogue CyModelHub**. Si le service est indisponible, installez-le avec **Télécharger CyModelHub** ou renseignez le chemin du service dans les réglages (`CyModelHubService.exe` sous Windows, `CyModelHubService` sous Linux). Un catalogue sans modèle compatible peut tout de même signifier que le service répond.
3. Activez un profil compatible. **Fichiers partagés prêts** signifie que CyImageLab peut lire directement les fichiers vérifiés de CyModelHub. **Télécharger et activer** confie le téléchargement à ce service ou rejoint une installation en cours. Les fichiers déjà présents dans l’ancien cache local restent utilisables.
4. Enregistrez les réglages et relancez l’analyse correspondante. Examinez son état et ses diagnostics dans le résultat. Le téléchargement des poids n’installe pas les dépendances Python.

CyImageLab vérifie la taille, le SHA-256 et la révision du dépôt lorsqu’elle est connue avant d’accepter les fichiers partagés. Le service reste actif à la fermeture de CyImageLab. Pour un modèle absent, non vérifié, incompatible ou ambigu, suivez les [contrôles de dépannage des modèles](doc:troubleshooting#models).

Florence-2 et Qwen2.5-VL décrivent les images. DDA et UnivFD fournissent des scores d’image de synthèse. CAT-Net et SAFIRE produisent des signaux de localisation. Watermark Anything recherche les motifs propres à ses filigranes. Les profils et poids disponibles dépendent du catalogue configuré.

La requête externe **Vision IA** et les modèles forensiques locaux suivent deux parcours distincts. Le fournisseur de vision choisi ne reçoit l’aperçu que lorsque vous l’envoyez. Un modèle local traite l’image sur cet ordinateur avec l’environnement configuré. Consultez la licence de chaque modèle avant de télécharger ses poids.
