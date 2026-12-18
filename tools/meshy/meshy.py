"""Meshy API helper for Rifts content. Every task's credit cost is appended
to credits_log.csv next to this file.

Usage (MESHY_API_KEY in env):
  python meshy.py balance
  python meshy.py image <out.png> --prompt "..." [--ref a.png ...] [--aspect 3:4]
  python meshy.py model <out_dir> --image img.png [--polys 15000] [--pose a-pose|t-pose|none] [--texture-prompt "..."]
      [--detail]   high-detail models (2026-12-04): Meshy's newest model with its Ultra geometry pass, remeshed to
                   --polys (up to 300000), 4K PBR textures, and the full mesh before remeshing (pre_remeshed.glb,
                   to bake detail from). About 35 credits instead of 15.
  python meshy.py rig <out_dir> --task <image-to-3d task id | model.glb> [--height 1.8]
  python meshy.py anim <out.glb> --rig <rig task id> --actions 0,30,15
"""
import argparse, base64, csv, http.client, io, json, os, sys, time, urllib.error, urllib.request

API = "https://api.meshy.ai/openapi"
HERE = os.path.dirname(os.path.abspath(__file__))
LOG = os.path.join(HERE, "credits_log.csv")


def call(method, path, body=None):
    req = urllib.request.Request(API + path, method=method, data=json.dumps(body).encode() if body else None,
                                 headers={"Authorization": "Bearer " + os.environ["MESHY_API_KEY"],
                                          "Content-Type": "application/json"})
    # A dropped connection is tried again (a status poll only: a POST could start a second paid task).
    for attempt in range(8):
        try:
            with urllib.request.urlopen(req, timeout=180) as r:
                return json.loads(r.read())
        except urllib.error.HTTPError as e:
            sys.exit("Meshy %s %s -> %d: %s" % (method, path, e.code, e.read().decode(errors="replace")[:500]))
        except (urllib.error.URLError, ConnectionError, http.client.HTTPException) as e:
            if method != "GET" or attempt == 7: raise
            print("retrying after", e, flush=True)
            time.sleep(3 + attempt * 2)


def data_uri(path, max_side=1536):
    from PIL import Image
    im = Image.open(path).convert("RGB")
    im.thumbnail((max_side, max_side))
    buf = io.BytesIO(); im.save(buf, "PNG")
    return "data:image/png;base64," + base64.b64encode(buf.getvalue()).decode()


def wait(path, tid, label):
    """Polls a task to completion, logs its credits, returns the task."""
    while True:
        t = call("GET", "%s/%s" % (path, tid))
        if t["status"] in ("SUCCEEDED", "FAILED", "CANCELED"):
            break
        time.sleep(10)
    # One write per row: several tasks often finish at once in parallel runs.
    buf = io.StringIO()
    csv.writer(buf, lineterminator="\n").writerow(
        [time.strftime("%Y-%m-%d %H:%M"), path, tid, label, t["status"], t.get("consumed_credits", "")])
    # Windows append isn't atomic across processes - hold a lock file while writing.
    lock = LOG + ".lock"
    for _ in range(100):
        try:
            fd = os.open(lock, os.O_CREAT | os.O_EXCL); break
        except (FileExistsError, PermissionError):   # (Windows reports a lock being deleted as denied)
            time.sleep(0.1)
    else:
        fd = None
    try:
        with open(LOG, "a", newline="") as f:
            f.write(buf.getvalue())
    finally:
        if fd is not None:
            os.close(fd); os.remove(lock)
    print(label, t["status"], "credits", t.get("consumed_credits"), flush=True)
    if t["status"] != "SUCCEEDED":
        print(json.dumps(t.get("task_error")), file=sys.stderr)
    return t


def fetch(url, dst):
    os.makedirs(os.path.dirname(os.path.abspath(dst)), exist_ok=True)
    for attempt in range(8):
        try:
            urllib.request.urlretrieve(url, dst)
            return dst
        except (urllib.error.URLError, ConnectionError, http.client.HTTPException) as e:
            if attempt == 7: raise
            print("retrying download after", e, flush=True)
            time.sleep(3 + attempt * 2)


def generate_image(out, prompt, refs=(), aspect="1:1"):
    """Text-to-image (or image-to-image with refs) with nano-banana-pro; saves to out."""
    if refs:
        body = {"ai_model": "nano-banana-pro", "prompt": prompt, "reference_image_urls": [data_uri(r) for r in refs],
                "aspect_ratio": aspect}
        path = "/v1/image-to-image"
    else:
        body = {"ai_model": "nano-banana-pro", "prompt": prompt, "aspect_ratio": aspect}
        path = "/v1/text-to-image"
    tid = call("POST", path, body)["result"]
    t = wait(path, tid, os.path.basename(out))
    if t["status"] == "SUCCEEDED":
        fetch(t["image_urls"][0], out); print("saved", out, "task", tid)
    return t["status"] == "SUCCEEDED"


def save_model(out, tid, log=True):
    """Waits for an image-to-3d task and saves its model, textures, views and task.json into out."""
    if log:
        t = wait("/v1/image-to-3d", tid, os.path.basename(out.rstrip("/\\")))
    else:
        while (t := call("GET", "/v1/image-to-3d/" + tid))["status"] not in ("SUCCEEDED", "FAILED", "CANCELED"):
            time.sleep(10)
    if t["status"] == "SUCCEEDED":
        fetch(t["model_urls"]["glb"], os.path.join(out, "model.glb"))
        if t["model_urls"].get("pre_remeshed_glb"):
            fetch(t["model_urls"]["pre_remeshed_glb"], os.path.join(out, "pre_remeshed.glb"))
        for k, u in (t.get("texture_urls") or [{}])[0].items():
            fetch(u, os.path.join(out, "tex_%s.png" % k))
        for k, u in (t.get("thumbnail_urls") or {}).items():
            fetch(u, os.path.join(out, "view_%s.png" % k))
        json.dump(t, open(os.path.join(out, "task.json"), "w"), indent=1)
        print("saved", out, "task", tid)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("cmd"); ap.add_argument("out", nargs="?")
    ap.add_argument("--prompt"); ap.add_argument("--ref", action="append", default=[])
    ap.add_argument("--aspect", default="3:4"); ap.add_argument("--image")
    ap.add_argument("--polys", type=int, default=15000); ap.add_argument("--pose", default="a-pose")
    ap.add_argument("--texture-prompt"); ap.add_argument("--task"); ap.add_argument("--rig")
    ap.add_argument("--height", type=float, default=1.8); ap.add_argument("--actions")
    ap.add_argument("--detail", action="store_true")
    a = ap.parse_args()

    if a.cmd == "balance":
        print(call("GET", "/v1/balance"))
    elif a.cmd == "image":
        generate_image(a.out, a.prompt, a.ref, a.aspect)
    elif a.cmd == "model":
        # Smart Topology: clean game topology at the target count; PBR adds the normal map.
        body = {"image_url": data_uri(a.image, 2048), "model_type": "smart-topology", "target_polycount": a.polys,
                "should_texture": True, "enable_pbr": True, "texture_resolution": "2k",
                "multi_view_thumbnails": True}
        if a.detail:
            body = {"image_url": data_uri(a.image, 2048), "ai_model": "latest", "geometry_resolution": "2k",
                    "should_remesh": True, "topology": "triangle", "target_polycount": a.polys,
                    "save_pre_remeshed_model": True, "should_texture": True, "enable_pbr": True,
                    "texture_resolution": "4k", "multi_view_thumbnails": True}
        if a.pose != "none": body["pose_mode"] = a.pose     # a-pose / t-pose for characters; none for objects
        if a.texture_prompt: body["texture_prompt"] = a.texture_prompt
        tid = call("POST", "/v1/image-to-3d", body)["result"]
        print("submitted image-to-3d task", tid, flush=True)   # (to pick it up again: fetch3d <out_dir> --task <id>)
        save_model(a.out, tid)
    elif a.cmd == "fetch3d":
        # Picks up an image-to-3d task already submitted (and paid for) whose download was cut off: no new charge.
        save_model(a.out, a.task, log=False)
    elif a.cmd == "recent":
        for t in call("GET", "/v1/image-to-3d?page_size=5&sort_by=-created_at"):
            print(t["id"], t["status"], time.strftime("%Y-%m-%d %H:%M", time.localtime(t["created_at"] / 1000)))
    elif a.cmd == "rig":
        if a.task.lower().endswith(".glb"):
            # A local model (tasks are deleted after 3 days): sent inline as a data URI.
            with open(a.task, "rb") as f:
                src = {"model_url": "data:application/octet-stream;base64," + base64.b64encode(f.read()).decode()}
        else:
            src = {"input_task_id": a.task}
        tid = call("POST", "/v1/rigging", dict(src, height_meters=a.height))["result"]
        t = wait("/v1/rigging", tid, "rig " + a.task[:8])
        if t["status"] == "SUCCEEDED":
            fetch(t["result"]["rigged_character_glb_url"], os.path.join(a.out, "rigged.glb"))
            json.dump(t, open(os.path.join(a.out, "rig_task.json"), "w"), indent=1)
            print("saved", a.out, "rig task", tid)
    elif a.cmd == "anim":
        ids = [int(x) for x in a.actions.split(",")]
        body = {"rig_task_id": a.rig, "action_ids": ids} if len(ids) > 1 else {"rig_task_id": a.rig, "action_id": ids[0]}
        tid = call("POST", "/v1/animations", body)["result"]
        t = wait("/v1/animations", tid, "anim " + a.actions)
        if t["status"] == "SUCCEEDED":
            fetch(t["result"]["animation_glb_url"], a.out); print("saved", a.out, "task", tid)
    else:
        sys.exit(__doc__)


if __name__ == "__main__":
    main()
