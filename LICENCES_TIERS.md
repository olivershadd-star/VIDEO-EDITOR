# Ce que Picture Forge utilise

| Élément | Rôle | Licence | Source |
|---|---|---|---|
| JUCE 8.0.6 | fenêtre, son | AGPL-3.0 | https://github.com/juce-framework/JUCE |
| FFmpeg (version « essentials » de gyan.dev, programme séparé dans `Outils`) | lire et écrire les vidéos | GPL-3.0 | https://ffmpeg.org et https://github.com/GyanD/codexffmpeg |
| ONNX Runtime 1.20.1 | faire tourner l'IA sur le processeur ou la carte | MIT | https://github.com/microsoft/onnxruntime |
| DirectML 1.15.4 (Microsoft) | parler à la carte graphique, toutes marques | licence Microsoft, redistribuable | https://www.nuget.org/packages/Microsoft.AI.DirectML |
| CLIP ViT-B/32 (OpenAI) | reconnaître les images | MIT | https://github.com/openai/CLIP |
| clip-ViT-B-32-multilingual-v1 (UKP Lab, sentence-transformers) | comprendre les phrases en français | Apache-2.0 | https://huggingface.co/sentence-transformers/clip-ViT-B-32-multilingual-v1 |
| YuNet (Shiqi Yu, OpenCV Zoo) | repérer les visages | MIT | https://github.com/opencv/opencv_zoo/tree/main/models/face_detection_yunet |
| U²-Net, version légère (Xuebin Qin et al.) | détacher le sujet de son fond | Apache-2.0 | https://github.com/xuebinqin/U-2-Net, fichier fourni par https://github.com/danielgatis/rembg |
| Robust Video Matting (Shanchuan Lin et al.) | détourer les personnes, d'image en image | GPL-3.0 | https://github.com/PeterL1n/RobustVideoMatting |
| BiRefNet, version légère (Peng Zheng et al.) | détourer tout le reste, contours fins | MIT | https://github.com/ZhengPeng7/BiRefNet, fichier fourni par https://github.com/danielgatis/rembg |
| TransNetV2 (Tomáš Souček) | deuxième avis sur les coupes | MIT | https://github.com/soCzech/TransNetV2, poids du paquet `transnetv2-pytorch` |
| RIFE 4.6 et rife-ncnn-vulkan (hzwer, nihui ; programme séparé dans `Outils`) | ralentis fluides | MIT | https://github.com/nihui/rife-ncnn-vulkan |
| Composants Visual C++ (Microsoft) | demandés par ONNX Runtime | redistribuables | https://learn.microsoft.com/cpp |

Les deux modèles CLIP sont convertis et allégés par `tools/fabriquer_ia.py`. YuNet, U²-Net, Robust Video Matting et RIFE sont livrés tels quels. TransNetV2 est converti par `tools/fabriquer_coupes.py`. BiRefNet est réécrit par `tools/alleger_detourage.py` pour demander moins de mémoire ; le résultat est comparé à l'original à chaque fabrication.
