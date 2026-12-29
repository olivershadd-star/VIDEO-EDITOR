"""Fabrique le dossier IA de Picture Forge a partir des modeles libres d'origine.

- images : CLIP ViT-B/32 (OpenAI, licence MIT)
- texte  : clip-ViT-B-32-multilingual-v1 (sentence-transformers, licence Apache 2.0), qui comprend le francais

Les deux sont convertis en ONNX et alleges (nombres sur 8 bits) pour tourner sur un processeur ordinaire.
Usage : python fabriquer_ia.py dossier_de_sortie
"""
import json
import sys
from pathlib import Path

import numpy as np
import onnxruntime as ort
import torch
from onnxruntime.quantization import QuantType, quantize_dynamic
from PIL import Image
from sentence_transformers import SentenceTransformer

out = Path(sys.argv[1])
work = out / "travail"
work.mkdir(parents=True, exist_ok=True)

print("Chargement des modeles d'origine")
text = SentenceTransformer("sentence-transformers/clip-ViT-B-32-multilingual-v1", device="cpu")
vision = SentenceTransformer("sentence-transformers/clip-ViT-B-32", device="cpu")
clip = vision[0].model.eval()
bert, dense = text[0].auto_model.eval(), text[2].linear.eval()
bert.config._attn_implementation = "eager"
for m in (clip, bert, dense):
    m.requires_grad_(False)


class Vision(torch.nn.Module):
    def __init__(self):
        super().__init__()
        self.clip = clip

    def forward(self, image):
        return self.clip.get_image_features(pixel_values=image)


class Text(torch.nn.Module):
    def __init__(self):
        super().__init__()
        self.bert, self.dense = bert, dense

    def forward(self, mots, masque):
        h = self.bert(input_ids=mots, attention_mask=masque)[0]
        m = masque.unsqueeze(-1).to(h.dtype)
        return self.dense((h * m).sum(1) / m.sum(1).clamp(min=1e-9))


print("Conversion")
with torch.no_grad():
    torch.onnx.export(Vision().eval(), (torch.zeros(1, 3, 224, 224),), str(work / "images.onnx"), input_names=["image"],
                      output_names=["sens"], opset_version=17)
    torch.onnx.export(Text().eval(), (torch.ones(1, 7, dtype=torch.long), torch.ones(1, 7, dtype=torch.long)), str(work / "texte.onnx"),
                      input_names=["mots", "masque"], output_names=["sens"], opset_version=17,
                      dynamic_axes={"mots": {1: "n"}, "masque": {1: "n"}})

print("Allegement")
quantize_dynamic(work / "images.onnx", out / "images.onnx", weight_type=QuantType.QInt8, per_channel=True, reduce_range=True, op_types_to_quantize=["MatMul"])
quantize_dynamic(work / "texte.onnx", out / "texte.onnx", weight_type=QuantType.QInt8, per_channel=False, reduce_range=True, op_types_to_quantize=["MatMul", "Gather"])

vocab = text.tokenizer.get_vocab()
words = [""] * (max(vocab.values()) + 1)
for w, i in vocab.items():
    words[i] = w
(out / "mots.txt").write_bytes("\n".join(words).encode("utf-8"))

print("Feuille de verification (sert aux essais automatiques)")
check = out.parent / "verification"
check.mkdir(exist_ok=True)
phrases = ["un visage dans le noir", "une usine, des cheminées industrielles", "L'été brûlé, à l'aube…", "« la machine avale le jour »",
           "des étincelles de soudure", "de l'eau qui coule", "HURk 2026 : rien ne s'arrête !", "Straßenbahn in München", "œil"]
rows = []
for p in phrases:
    ids = text.tokenizer(p)["input_ids"]
    rows.append({"texte": p, "mots": ids, "sens": [round(float(x), 6) for x in text.encode(p)]})

from skimage import data  # photos libres fournies avec scikit-image

choices = ["un chat", "une tasse de café", "une fusée qui décolle", "une femme en combinaison spatiale", "une usine"]
images = []
for name, picture, expected in (("chat.png", data.chelsea(), 0), ("cafe.png", data.coffee(), 1), ("fusee.png", data.rocket(), 2), ("astronaute.png", data.astronaut(), 3)):
    im = Image.fromarray(picture).convert("RGB")
    s = min(im.size)
    im = im.crop(((im.width - s) // 2, (im.height - s) // 2, (im.width - s) // 2 + s, (im.height - s) // 2 + s)).resize((448, 448), Image.BICUBIC)
    im.save(check / name)
    images.append({"fichier": name, "sens": [round(float(x), 6) for x in vision.encode(im)], "choix": choices, "attendu": choices[expected]})
(check / "verification.json").write_text(json.dumps({"phrases": rows, "images": images}, ensure_ascii=False), encoding="utf-8")

for f in ("images.onnx", "texte.onnx"):
    s = ort.InferenceSession(str(out / f), providers=["CPUExecutionProvider"])
    print(f, round((out / f).stat().st_size / 1e6), "Mo", [i.name for i in s.get_inputs()], [o.shape for o in s.get_outputs()])
    if f == "texte.onnx":
        for r in rows:
            y = s.run(None, {"mots": np.array([r["mots"]]), "masque": np.ones((1, len(r["mots"])), dtype=np.int64)})[0][0]
            x = np.array(r["sens"])
            print("  accord", round(float(x @ y / np.linalg.norm(x) / np.linalg.norm(y)), 4), r["texte"])

for f in work.iterdir():
    f.unlink()
work.rmdir()
(out / "LISEZ-MOI.txt").write_text(
    "Le regard de Picture Forge : tourne sur ton processeur, sans internet.\r\n\r\n"
    "images.onnx : CLIP ViT-B/32, OpenAI, licence MIT.\r\n"
    "texte.onnx et mots.txt : clip-ViT-B-32-multilingual-v1, sentence-transformers (UKP Lab), licence Apache 2.0.\r\n"
    "Convertis et alleges par tools/fabriquer_ia.py du depot VIDEO-EDITOR.\r\n", encoding="utf-8")
