"""Copies named animation clips from one GLB into another of the same rig.

The shipped character (body + grip curl + cover masks + normal map) is the
end of a long build; adding a clip shouldn't mean rebuilding it. Merge new
clips into the rig's source with merge_clips.py (mirroring as needed), then
copy just those clips across with this: channels are matched to joints by
node name, and the keyframe data is appended to the target's binary chunk.
The two files' joints must share their rest transforms (checked).

Usage: python add_clips.py <target.glb> <source.glb> <out.glb> <ClipName> [ClipName ...]
"""
import struct, sys
from glbio import Glb


def main():
    tgt, src, out, names = Glb(sys.argv[1]), Glb(sys.argv[2]), sys.argv[3], sys.argv[4:]
    T, S = tgt.json, src.json
    by_name = {n.get("name"): i for i, n in enumerate(T["nodes"])}
    for n in S["nodes"]:
        m = by_name.get(n.get("name"))
        if m is None: continue
        for f in ("translation", "rotation", "scale"):
            a, b = n.get(f), T["nodes"][m].get(f)
            # Relative: a Blender round trip (retarget_clips.py) moves rests by float noise.
            if a and b and max(abs(x - y) for x, y in zip(a, b)) > 1e-4 * max(1.0, max(abs(x) for x in a)):
                sys.exit("add_clips: %s's rest %s differs - not the same rig" % (n.get("name"), f))
    have = {a["name"] for a in T.get("animations", [])}
    copied = {}

    def copy_accessor(i):
        if i in copied: return copied[i]
        a = dict(S["accessors"][i])
        bv = S["bufferViews"][a["bufferView"]]
        n = {"SCALAR": 1, "VEC3": 3, "VEC4": 4}[a["type"]]
        assert a["componentType"] == 5126, "float keyframes only"
        stride = bv.get("byteStride", 4 * n)
        off = bv.get("byteOffset", 0) + a.get("byteOffset", 0)
        data = b"".join(bytes(src.bin[off + k * stride: off + k * stride + 4 * n]) for k in range(a["count"]))
        while len(tgt.bin) % 4: tgt.bin += b"\0"
        T["bufferViews"].append({"buffer": 0, "byteOffset": len(tgt.bin), "byteLength": len(data)})
        tgt.bin += data
        a["bufferView"] = len(T["bufferViews"]) - 1
        a.pop("byteOffset", None)
        T["accessors"].append(a)
        copied[i] = len(T["accessors"]) - 1
        return copied[i]

    for name in names:
        anim = next((a for a in S.get("animations", []) if a["name"] == name), None)
        if anim is None: sys.exit("add_clips: no clip %s in source" % name)
        if name in have: sys.exit("add_clips: target already has %s" % name)
        samplers, channels = [], []
        for ch in anim["channels"]:
            node = by_name.get(S["nodes"][ch["target"]["node"]].get("name"))
            if node is None: continue
            s = anim["samplers"][ch["sampler"]]
            samplers.append({"input": copy_accessor(s["input"]), "output": copy_accessor(s["output"]),
                             "interpolation": s.get("interpolation", "LINEAR")})
            channels.append({"sampler": len(samplers) - 1, "target": {"node": node, "path": ch["target"]["path"]}})
        T.setdefault("animations", []).append({"name": name, "samplers": samplers, "channels": channels})
        print("add_clips: %s (%d channels)" % (name, len(channels)))
    tgt.save(out)


if __name__ == "__main__":
    main()
