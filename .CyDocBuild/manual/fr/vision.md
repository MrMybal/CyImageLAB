---
id: vision
title: Vision et réglage des modèles
description: Choisir un fournisseur de vision, afficher les annotations et régler les modèles locaux facultatifs.
section: Espace de travail
parent: overview
order: 2
sourceRevision: 1
---

## Envoyer un aperçu {#send-a-preview}

1. Ouvrez une image et choisissez **Vision IA** dans la barre de menus.
2. Sélectionnez un fournisseur. Saisissez l’identifiant exact du modèle et vérifiez l’adresse du service. Pour une adresse personnalisée, indiquez explicitement le nom de la variable de clé API si nécessaire. Définissez sa valeur dans l’environnement avant de lancer l’application.
3. Saisissez une question facultative et choisissez **Envoyer l’aperçu**. Le service sélectionné reçoit un aperçu PNG de la frame décodée et la consigne. HTTP est disponible en boucle locale. Les services distants utilisent HTTPS.
4. Lisez la description dans le résultat de vision et sélectionnez une annotation pour la situer sur la frame. Le modèle estime les cadres. Consultez le rapport forensique pour les indices de provenance et de modification.

CyToolsCore fournit le catalogue des fournisseurs et exécute la requête. Le dialogue prend en charge les services compatibles Chat Completions, Ollama, OpenAI, Anthropic, OpenRouter, LM Studio et llama.cpp.

## Régler les modèles d’analyse locaux {#local-models}

Ouvrez **Réglages → Modèles** pour télécharger et activer un profil, puis relancez l’analyse correspondante. L’inférence locale nécessite un environnement Python doté des dépendances du profil choisi. Sélectionnez l’exécutable Python et le périphérique CPU ou CUDA, puis vérifiez le dossier du cache dans les réglages. Le catalogue indique les fichiers des modèles, leurs licences et les empreintes vérifiées au téléchargement.

Florence-2 et Qwen2.5-VL décrivent les images. DDA et UnivFD fournissent des scores d’image de synthèse. CAT-Net et SAFIRE produisent des signaux de localisation. Watermark Anything recherche les motifs propres à ses filigranes. Les profils et poids disponibles dépendent du catalogue configuré.
