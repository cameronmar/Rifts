"""Generates the Rifts UI art kit with Meshy image-to-image, using the menu
concept art as style references (steel + gold, blue gems).

Usage: python gen_ui_kit.py <out_dir> [piece ...]   (MESHY_API_KEY in env)
Each piece costs ~9 credits (nano-banana-pro)."""
import base64, io, json, os, sys, time, urllib.request
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", ".."))
REFS = [os.path.join(ROOT, "3D Assets", "Menus", f) for f in
        ("Meshy_AI_inventory-menu-concept.png", "Meshy_AI_character-menu-concept.png", "Meshy_AI_title-screen-rifts.png")]
KEY = os.environ["MESHY_API_KEY"]

STYLE = ("Match the exact art style, materials and colours of the reference game UI: dark engraved gunmetal steel, "
         "polished antique gold filigree trim, small glowing blue sapphire gems, dark fantasy, high detail, crisp edges. "
         "Show ONLY the single UI element described, perfectly front-facing and orthographic, centred, symmetric, "
         "no text, no letters, no icons, no characters, no scenery, nothing else in frame.")

PIECES = {
    "panel_frame": ("4:3", True, "A large empty rectangular menu window frame: thick ornate steel border with gold filigree corners and a small blue gem at the top centre, "
                                  "the interior is a flat, plain, very dark charcoal-navy panel with no decoration. Border thickness about 6% of the width, even on all sides."),
    "title_plaque": ("16:9", True, "A wide horizontal title nameplate banner: dark steel plaque with gold scrollwork ends and a blue gem centred above it, empty flat dark centre for a title. Wide and short, about 5:1."),
    "button_gold": ("16:9", True, "A wide horizontal game menu button: bevelled polished gold rim around a raised dark bronze-brown face, pointed ornamental ends, slight top highlight, very wide and short (about 6:1), empty face."),
    "button_steel": ("16:9", True, "A wide horizontal secondary menu button: bevelled dark gunmetal steel face with a thin gold border, pointed ornamental ends, very wide and short (about 6:1), empty face."),
    "tab": ("16:9", True, "A small horizontal tab button: dark steel plate with thin gold edging and slightly angled ends, about 3:1, empty face."),
    "slot_frame": ("1:1", True, "A square inventory item slot: thin bevelled steel and gold frame with tiny gold corner ornaments, interior is plain flat very dark charcoal."),
    "socket_ring": ("1:1", True, "A circular socket ring: round bevelled steel ring with gold filigree rim and four tiny gold studs, interior is a plain flat very dark charcoal disc."),
    "hud_plate": ("16:9", True, "A compact horizontal HUD status plate for a mobile game: dark steel panel with gold trim, a round shield emblem socket on the left, the rest empty flat dark space for bars, about 3:1."),
    "minimap_frame": ("1:1", True, "A square minimap frame: thick ornate steel border with gold filigree corners and a blue gem at the top, interior plain flat black."),
    "close_button": ("1:1", True, "A small square close button: bevelled steel plate with gold rim and an engraved gold X in the middle."),
    "action_button": ("1:1", True, "A large circular combat action button: heavy gold-rimmed round button with an engraved dark steel face and subtle blue gem accents around the rim, empty centre."),
    "joystick_ring": ("1:1", True, "A circular virtual joystick base: thin ornate steel and gold ring with four small blue gems at north east south west, centre fully empty and transparent."),
}


def data_uri(path, max_side=1024):
    im = Image.open(path).convert("RGB")
    im.thumbnail((max_side, max_side))
    buf = io.BytesIO(); im.save(buf, "JPEG", quality=88)
    return "data:image/jpeg;base64," + base64.b64encode(buf.getvalue()).decode()


def call(method, url, body=None):
    req = urllib.request.Request(url, method=method, headers={"Authorization": "Bearer " + KEY, "Content-Type": "application/json"},
                                 data=json.dumps(body).encode() if body else None)
    with urllib.request.urlopen(req, timeout=120) as r:
        return json.loads(r.read())


def main():
    out = sys.argv[1]; os.makedirs(out, exist_ok=True)
    names = sys.argv[2:] or list(PIECES)
    refs = [data_uri(p) for p in REFS]
    tasks = {}
    for n in names:
        aspect, rmbg, desc = PIECES[n]
        body = {"ai_model": "nano-banana-pro", "prompt": desc + " " + STYLE, "reference_image_urls": refs,
                "aspect_ratio": aspect, "remove_background": rmbg}
        tasks[n] = call("POST", "https://api.meshy.ai/openapi/v1/image-to-image", body)["result"]
        print("submitted", n, tasks[n], flush=True)
    pending = dict(tasks)
    while pending:
        time.sleep(8)
        for n, tid in list(pending.items()):
            t = call("GET", "https://api.meshy.ai/openapi/v1/image-to-image/" + tid)
            if t["status"] in ("SUCCEEDED", "FAILED", "CANCELED"):
                del pending[n]
                if t["status"] == "SUCCEEDED":
                    urllib.request.urlretrieve(t["image_urls"][0], os.path.join(out, n + ".png"))
                    print("done", n, "credits", t.get("consumed_credits"), flush=True)
                else:
                    print("FAILED", n, t.get("task_error"), flush=True)


if __name__ == "__main__":
    main()
