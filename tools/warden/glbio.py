"""Minimal GLB reader/writer for editing vertex data in place (no Blender
round trip, so nodes, skins and animations stay byte-for-byte as exported).

    g = Glb(path); pos = g.read(accessor_index); g.write(accessor_index, rows); g.save(path)
"""
import json, struct

_FMT = {5126: ('f', 4), 5125: ('I', 4), 5123: ('H', 2), 5121: ('B', 1)}
_N = {'SCALAR': 1, 'VEC2': 2, 'VEC3': 3, 'VEC4': 4, 'MAT4': 16}


class Glb:
    def __init__(self, path):
        b = open(path, 'rb').read()
        jl = struct.unpack('<I', b[12:16])[0]
        self.json = json.loads(b[20:20 + jl])
        o = 20 + jl
        bl = struct.unpack('<I', b[o:o + 4])[0]
        self.bin = bytearray(b[o + 8:o + 8 + bl])

    def _layout(self, i):
        a = self.json['accessors'][i]
        bv = self.json['bufferViews'][a['bufferView']]
        n = _N[a['type']]
        fmt, size = _FMT[a['componentType']]
        off = bv.get('byteOffset', 0) + a.get('byteOffset', 0)
        return a, n, fmt, off, bv.get('byteStride', size * n)

    def read(self, i):
        a, n, fmt, off, st = self._layout(i)
        rows = [struct.unpack_from('<%d%s' % (n, fmt), self.bin, off + k * st) for k in range(a['count'])]
        if a.get('normalized') and fmt != 'f':
            mx = {'H': 65535.0, 'B': 255.0}[fmt]
            rows = [tuple(x / mx for x in r) for r in rows]
        return rows if n > 1 else [r[0] for r in rows]

    def write(self, i, rows):
        """Overwrites a float accessor with same-count rows; refreshes min/max."""
        a, n, fmt, off, st = self._layout(i)
        assert fmt == 'f' and len(rows) == a['count']
        for k, r in enumerate(rows):
            struct.pack_into('<%df' % n, self.bin, off + k * st, *r)
        if 'min' in a:
            a['min'] = [min(r[c] for r in rows) for c in range(n)]
            a['max'] = [max(r[c] for r in rows) for c in range(n)]

    def append(self, rows, component, type_, target=None):
        """Adds an accessor (own buffer view at the end of the binary) and
        returns its index - for data whose count or type changes."""
        fmt, size = _FMT[component]
        n = _N[type_]
        while len(self.bin) % 4: self.bin += b'\0'
        off = len(self.bin)
        for r in rows:
            self.bin += struct.pack('<%d%s' % (n, fmt), *(r if n > 1 else (r,)))
        bv = {'buffer': 0, 'byteOffset': off, 'byteLength': len(self.bin) - off}
        if target: bv['target'] = target
        self.json['bufferViews'].append(bv)
        acc = {'bufferView': len(self.json['bufferViews']) - 1, 'componentType': component,
               'count': len(rows), 'type': type_}
        self.json['accessors'].append(acc)
        return len(self.json['accessors']) - 1

    def node_index(self, name):
        return next(k for k, nd in enumerate(self.json['nodes']) if nd.get('name') == name)

    def save(self, path):
        js = json.dumps(self.json, separators=(',', ':')).encode()
        while len(js) % 4: js += b' '
        buf = bytes(self.bin)
        while len(buf) % 4: buf += b'\0'
        self.json['buffers'][0]['byteLength'] = len(buf)
        js = json.dumps(self.json, separators=(',', ':')).encode()
        while len(js) % 4: js += b' '
        out = struct.pack('<III', 0x46546C67, 2, 12 + 8 + len(js) + 8 + len(buf))
        out += struct.pack('<II', len(js), 0x4E4F534A) + js + struct.pack('<II', len(buf), 0x004E4942) + buf
        open(path, 'wb').write(out)


# Column-major 4x4 helpers (glTF convention).
def mat_mul(a, b):
    return [sum(a[r + 4 * k] * b[k + 4 * c] for k in range(4)) for c in range(4) for r in range(4)]


def mat_inv(m):
    """General 4x4 inverse (column-major in, column-major out)."""
    a = [[m[r + 4 * c] for c in range(4)] for r in range(4)]
    inv = [[float(r == c) for c in range(4)] for r in range(4)]
    for c in range(4):
        p = max(range(c, 4), key=lambda r: abs(a[r][c]))
        a[c], a[p] = a[p], a[c]; inv[c], inv[p] = inv[p], inv[c]
        d = a[c][c]
        a[c] = [x / d for x in a[c]]; inv[c] = [x / d for x in inv[c]]
        for r in range(4):
            if r != c and a[r][c]:
                f = a[r][c]
                a[r] = [x - f * y for x, y in zip(a[r], a[c])]
                inv[r] = [x - f * y for x, y in zip(inv[r], inv[c])]
    return [inv[r][c] for c in range(4) for r in range(4)]


def mat_point(m, p):
    return tuple(m[r] * p[0] + m[4 + r] * p[1] + m[8 + r] * p[2] + m[12 + r] for r in range(3))


def mat_dir(m, d):
    return tuple(m[r] * d[0] + m[4 + r] * d[1] + m[8 + r] * d[2] for r in range(3))
