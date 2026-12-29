"""Allege BiRefNet (Peng Zheng, licence MIT) pour Picture Forge : detourage_fin.onnx

L'original ecrit ses "convolutions deformables" avec des milliers d'operations qui demandent une dizaine de Go de memoire.
On les reecrit avec une lecture d'image a des positions libres (GridSample), qui donne les memes nombres, et on range les
poids sur 16 bits. Usage : python alleger_detourage.py original.onnx sortie.onnx [photo.png ...]   (photos : comparaison avec l'original)
"""
import os
import sys

import numpy as np
import onnx
import onnxruntime as ort
from onnx import TensorProto, helper, numpy_helper

source, target, photos = sys.argv[1], sys.argv[2], sys.argv[3:]
quiet = ort.SessionOptions()
quiet.log_severity_level = 3
quiet.graph_optimization_level = ort.GraphOptimizationLevel.ORT_ENABLE_BASIC      # calcule d'avance tout ce qui ne change jamais
quiet.optimized_model_filepath = target + ".base"
ort.InferenceSession(source, quiet, providers=["CPUExecutionProvider"])
m = onnx.load(target + ".base")
os.remove(target + ".base")
g = m.graph
shape = {v.name: [d.dim_value for d in v.type.tensor_type.shape.dim] for v in onnx.shape_inference.infer_shapes(m).graph.value_info}
shape.update({v.name: [d.dim_value for d in v.type.tensor_type.shape.dim] for v in g.input})
init = {i.name: i for i in g.initializer}
blocks = sorted({n.name.split("/atrous_conv/")[0] + "/atrous_conv/" for n in g.node if "/atrous_conv/" in n.name})

made = {o: n for n in g.node for o in n.output}


def constant(name, value):
    g.initializer.append(numpy_helper.from_array(value, name))
    return name


for p in blocks:
    mine = [n for n in g.node if any(o.startswith(p) for o in n.output)]
    pad = next(n for n in mine if n.op_type == "GatherND").input[0]          # l'image lue, avec sa marge : 1, C, Hp, Wp
    pad = made[made[pad].input[0]].input[0]
    where = next(n for n in mine if n.op_type == "Floor").input[0]          # positions a lire : 1, 1, points, (y, x), H, W
    strength = next(n for n in mine if n.op_type == "Mul" and any("Sigmoid" in i for i in n.input)).output[0]      # 1, points, H, W
    last = next(n for n in g.node if n.op_type == "Conv" and n.input[0].startswith(p) and "Reshape" in n.input[0])
    _, _, points, _, H, W = shape[where]
    _, C, Hp, Wp = shape[pad]
    weight = numpy_helper.to_array(init[last.input[1]])
    out = weight.shape[0]
    assert weight.shape[1:] == (C, round(points ** .5), round(points ** .5)), (p, weight.shape)
    weight = weight.reshape(out, C, points)
    new, sums = [], []

    def node(kind, inputs, name, **attributes):
        new.append(helper.make_node(kind, inputs, [p + name], name=p + name, **attributes))
        return p + name

    flat = node("Reshape", [where, constant(p + "s0", np.array([points, 2, H, W], np.int64))], "pf_pos")
    flat = node("Transpose", [flat], "pf_pos_t", perm=[0, 2, 3, 1])
    flat = node("Gather", [flat, constant(p + "xy", np.array([1, 0], np.int64))], "pf_pos_xy", axis=3)
    flat = node("Mul", [flat, constant(p + "k", np.array([2 / (Wp - 1), 2 / (Hp - 1)], np.float32))], "pf_pos_k")
    flat = node("Sub", [flat, constant(p + "un", np.array([1, 1], np.float32))], "pf_grid")
    for a in range(0, points, 7):                                            # par petits groupes : peu de memoire
        b, q = min(points, a + 7), f"pf_{a}_"
        n = b - a
        lo, hi, zero = constant(p + q + "a", np.array([a], np.int64)), constant(p + q + "b", np.array([b], np.int64)), constant(p + q + "0", np.array([0], np.int64))
        grid = node("Slice", [flat, lo, hi, zero], q + "g")
        grid = node("Reshape", [grid, constant(p + q + "s1", np.array([1, n * H, W, 2], np.int64))], q + "grid")
        read = node("GridSample", [pad, grid], q + "read", mode="bilinear", padding_mode="border", align_corners=1)
        k = node("Slice", [strength, lo, hi, constant(p + q + "1", np.array([1], np.int64))], q + "k")
        k = node("Reshape", [k, constant(p + q + "s2", np.array([1, 1, n * H, W], np.int64))], q + "kk")
        read = node("Mul", [read, k], q + "mul")
        read = node("Reshape", [read, constant(p + q + "s3", np.array([1, C * n, H, W], np.int64))], q + "in")
        w = constant(p + q + "w", np.ascontiguousarray(weight[:, :, a:b]).reshape(out, C * n, 1, 1))
        sums.append(node("Conv", [read, w] + (list(last.input[2:3]) if a == 0 else []), q + "conv", kernel_shape=[1, 1]))
    total = sums[0]
    for i, s in enumerate(sums[1:]):
        total = node("Add", [total, s], f"pf_sum{i}")
    new[-1].output[0] = last.output[0]
    at = list(g.node).index(last)
    g.node.remove(last)
    for i, n in enumerate(new):
        g.node.insert(at + i, n)

# ce qui ne sert plus s'en va
need, keep = {o.name for o in g.output}, []
for n in reversed(list(g.node)):
    if any(o in need for o in n.output):
        need.update(i for i in n.input if i)
        keep.append(n)
del g.node[:]
g.node.extend(reversed(keep))
used = [i for i in g.initializer if i.name in need]
casts = []
for k, i in enumerate(used):
    if i.data_type == TensorProto.FLOAT and int(np.prod(i.dims)) > 1000:
        small = numpy_helper.from_array(numpy_helper.to_array(i).astype(np.float16), i.name + "_16")
        casts.append(helper.make_node("Cast", [small.name], [i.name], name="poids_" + str(k), to=TensorProto.FLOAT))
        used[k] = small
del g.initializer[:]
g.initializer.extend(used)
for k, n in enumerate(casts):
    g.node.insert(k, n)
del g.value_info[:]
keep = [o for o in m.opset_import if o.domain in ("", "ai.onnx")]
del m.opset_import[:]
m.opset_import.extend(keep)
onnx.checker.check_model(m)
onnx.save(m, target)
print(f"{len(blocks)} blocs reecrits, {len(g.node)} operations, {os.path.getsize(target) / 1e6:.0f} Mo")

for f in photos:
    from PIL import Image
    x = (np.asarray(Image.open(f).convert("RGB").resize((1024, 1024)), np.float32) / 255 - [.485, .456, .406]) / [.229, .224, .225]
    x = x.transpose(2, 0, 1)[None].astype(np.float32)
    o = ort.SessionOptions()
    o.enable_cpu_mem_arena = False
    a = ort.InferenceSession(source, o, providers=["CPUExecutionProvider"]).run(None, {g.input[0].name: x})[0]
    b = ort.InferenceSession(target, o, providers=["CPUExecutionProvider"]).run(None, {g.input[0].name: x})[0]
    a, b = 1 / (1 + np.exp(-a)), 1 / (1 + np.exp(-b))
    print(f, "ecart moyen", float(np.abs(a - b).mean()), "part du sujet", float((a > .5).mean()), float((b > .5).mean()))
    assert np.abs(a - b).mean() < 2e-3
