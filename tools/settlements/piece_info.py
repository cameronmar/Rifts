"""Looks up a settlement piece in pieces.json (the horde camp and the player's
town) or kits.json (the culture kits for every place on the map).

  python tools/settlements/piece_info.py names [priority]   every piece's name (kits up to that priority, default all)
  python tools/settlements/piece_info.py prompt <name>      its full Meshy prompt (the piece's own words + its style)
  python tools/settlements/piece_info.py polys <name>       its polygon budget
"""
import json, os, sys
HERE = os.path.dirname(os.path.abspath(__file__))


def load():
    p = json.load(open(os.path.join(HERE, "pieces.json"), encoding="utf-8"))
    k = json.load(open(os.path.join(HERE, "kits.json"), encoding="utf-8"))
    return p, k


def find(name):
    p, k = load()
    if name in p["pieces"]:
        piece = p["pieces"][name]
        return piece, p[piece.get("style", "_style")]
    piece = k["pieces"][name]
    return piece, k["_kits"][piece["kit"]]["style"]


if __name__ == "__main__":
    what = sys.argv[1]
    if what == "names":
        top = int(sys.argv[2]) if len(sys.argv) > 2 else 9
        p, k = load()
        names = list(p["pieces"]) + [n for n, v in k["pieces"].items() if v.get("priority", 3) <= top]
        print(" ".join(names))
    elif what == "prompt":
        piece, style = find(sys.argv[2])
        print(piece["prompt"] + ". " + style)
    elif what == "polys":
        print(find(sys.argv[2])[0]["polys"])
