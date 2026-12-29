"""Convertit TransNetV2 (Tomas Soucek, licence MIT) pour Picture Forge : modeles/coupes.onnx

Reconnait les changements de scene. Entrees : 100 images de 48 x 27 (rouge, vert, bleu, de 0 a 1) et la ressemblance
de leurs couleurs, calculee par Picture Forge. Sortie : pour chaque image, la chance qu'elle soit la derniere avant une coupe.
Usage : python fabriquer_coupes.py dossier_du_paquet_transnetv2_pytorch sortie.onnx
"""
import sys

import numpy as np
import onnx
import onnxruntime as ort
import torch
import torch.nn.functional as F

sys.path.insert(0, sys.argv[1])
from transnetv2_pytorch.transnetv2_pytorch import TransNetV2  # noqa: E402

T, W = 100, 101
net = TransNetV2(device="cpu").eval()
index = (torch.arange(T).view(T, 1) * (T + W - 1) + torch.arange(T).view(T, 1) + torch.arange(W).view(1, W)).reshape(-1)


def around(x):  # ressemblance de chaque image avec les 50 d'avant et les 50 d'apres
    x = F.pad(torch.matmul(x, x.transpose(1, 2)), [(W - 1) // 2, (W - 1) // 2])
    return x.reshape(1, -1).index_select(1, index).reshape(1, T, W)


class Cuts(torch.nn.Module):
    def __init__(self):
        super().__init__()
        self.net = net

    def forward(self, images, couleurs):
        n, x, seen = self.net, images, []
        for block in n.SDDCNN:
            x = block(x)
            seen.append(x)
        x = x.permute(0, 2, 3, 4, 1).reshape(1, T, -1)
        s = torch.cat([v.mean(dim=[3, 4]) for v in seen], dim=1).transpose(1, 2)
        s = n.frame_sim_layer.projection(s)
        s = s / s.pow(2).sum(2, keepdim=True).sqrt().clamp(min=1e-12)
        x = torch.cat([torch.relu(n.frame_sim_layer.fc(around(s))), x], 2)
        x = torch.cat([torch.relu(n.color_hist_layer.fc(couleurs)), x], 2)
        return torch.sigmoid(n.cls_layer1(torch.relu(n.fc1(x)))).reshape(1, T)


def colours(frames):
    return around(n) if (n := net.color_hist_layer.compute_color_histograms(frames)) is not None else None


torch.manual_seed(1)
base = torch.randint(0, 255, (1, 5, 27, 48, 3), dtype=torch.uint8)
frames = (base.repeat_interleave(20, 1).float() * .8 + torch.rand(1, T, 27, 48, 3) * 40).to(torch.uint8)
x, c = frames.permute(0, 4, 1, 2, 3).float() / 255, colours(frames)
with torch.no_grad():
    want = net.predict_raw(frames)[0].reshape(1, T).numpy()
    torch.onnx.export(Cuts().eval(), (x, c), sys.argv[2], input_names=["images", "couleurs"], output_names=["coupes"], opset_version=17, dynamo=False)
m = onnx.load(sys.argv[2])
got = ort.InferenceSession(sys.argv[2], providers=["CPUExecutionProvider"]).run(None, {"images": x.numpy(), "couleurs": c.numpy()})[0]
print("operations :", sorted({n.op_type for n in m.graph.node}))
print("ecart avec l'original :", float(np.abs(want - got).max()), " plus forte coupe :", float(got.max()), "images", np.where(got[0] > .5)[0])
assert np.abs(want - got).max() < 1e-3
