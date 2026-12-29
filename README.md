# Picture Forge

**Un morceau, des vidéos et des photos en vrac, et il en sort un clip.** Par ANKS Labs.

### [⬇ Télécharger la dernière version pour Windows](https://github.com/olivershadd-star/VIDEO-EDITOR/releases/latest)

Prends le fichier **Picture-Forge-…-Windows.zip**, décompresse-le en entier, double-clique sur **Picture Forge.exe**. Rien d'autre à installer. Pas de compte, pas d'internet, tout est gratuit.

> Si Windows affiche « Windows a protégé votre ordinateur » : *Informations complémentaires*, puis *Exécuter quand même*. C'est normal pour un programme sans signature payante.

![L'écran Montage](docs/ecran-3.png)

## Comment ça marche

1. **Banque.** Tu déposes tes vidéos et tes photos, même en vrac. Les vidéos sont découpées en scènes, que tu peux corriger et exporter, et une IA qui tourne sur ton PC forme les familles d'images toute seule. Tu cherches avec tes mots : « un visage dans le noir ».
2. **Morceau.** Le programme trouve le tempo, les kicks et les blocs (intro, couplet, refrain, drop, break…). Tu colles ton texte et tu le cales avec la barre d'espace. Chaque phrase appelle ses images.
3. **Montage.** Il tire trois versions. Tu gardes, tu jettes, tu verrouilles, tu relances. Les photos sont mises en mouvement : zooms, glissements, secousses au kick, rafales.
4. **Retouche.** Chaque plan se règle à la main : cadre, vitesse, couleur, superposition, détourage, passage, effets.
5. **Style.** Dix styles d'origine, cinquante effets qui peuvent suivre le kick, les basses ou les aigus, vingt-trois passages, et tes propres recettes.
6. **Rendu.** Le clip final est calculé en 1080p ou en 4K depuis tes fichiers d'origine, avec ton morceau. Un clip entier rien qu'avec des photos, c'est possible.

| Banque | Morceau |
|---|---|
| ![Banque](docs/ecran-1.png) | ![Morceau](docs/ecran-2.png) |
| **Style** | **Rendu** |
| ![Style](docs/ecran-4.png) | ![Rendu](docs/ecran-5.png) |

![Le découpage en scènes](docs/scenes.png)

![Le catalogue d'effets](docs/catalogue.png)

*Images d'exemple dessinées pour l'occasion.*

## Bon à savoir

- Windows 10 ou 11, 64 bits. Une carte graphique est utilisée si elle fait mieux que le processeur : bouton « Carte », puis « Tester la carte ». Sans elle, tout marche, mais le rendu final est long : lance-le le soir.
- Pour finir un clip sur une autre machine : Projet > « Emporter le projet ».
- La banque prend environ 1,5 Go par heure de vidéo. Tes fichiers d'origine ne sont jamais modifiés.
- L'IA trie, cherche et propose. Elle ne fabrique aucune image, sauf si tu allumes « Ralentis fluides » : elle dessine alors les images entre deux images.
- Avant de publier un clip, vérifie que tu as le droit d'utiliser les vidéos et les photos que tu as téléchargées.
- Le [mode d'emploi](docs/MODE_EMPLOI.txt) est aussi dans le zip.

## Licence

Picture Forge est libre (AGPL-3.0). Il s'appuie sur JUCE, FFmpeg, ONNX Runtime, CLIP, YuNet, U²-Net, BiRefNet, Robust Video Matting, TransNetV2 et RIFE : détails dans [LICENCES_TIERS.md](LICENCES_TIERS.md).

<details><summary>Pour compiler soi-même</summary>

Il faut CMake, un compilateur C++20, les sources de JUCE 8 et ONNX Runtime. La recette complète est dans `.github/workflows/windows.yml`. Le dossier `IA` se fabrique avec les scripts de `tools`. Les essais automatiques : `pf_tests essais`.

</details>
