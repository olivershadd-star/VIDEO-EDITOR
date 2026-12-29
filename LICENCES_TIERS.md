# Ce que Picture Forge utilise

| Élément | Rôle | Licence | Source |
|---|---|---|---|
| JUCE 8.0.6 | fenêtre, son | AGPL-3.0 | https://github.com/juce-framework/JUCE |
| FFmpeg (version « essentials » de gyan.dev, programme séparé dans `Outils`) | lire et écrire les vidéos | GPL-3.0 | https://ffmpeg.org et https://github.com/GyanD/codexffmpeg |
| ONNX Runtime 1.20.1 | faire tourner l'IA sur le processeur | MIT | https://github.com/microsoft/onnxruntime |
| CLIP ViT-B/32 (OpenAI) | reconnaître les images | MIT | https://github.com/openai/CLIP |
| clip-ViT-B-32-multilingual-v1 (UKP Lab, sentence-transformers) | comprendre les phrases en français | Apache-2.0 | https://huggingface.co/sentence-transformers/clip-ViT-B-32-multilingual-v1 |
| Composants Visual C++ (Microsoft) | demandés par ONNX Runtime | redistribuables | https://learn.microsoft.com/cpp |

Les deux modèles sont convertis et allégés par `tools/fabriquer_ia.py`.
