import argparse, json, urllib.request
p = argparse.ArgumentParser()
p.add_argument("text")
a = p.parse_args()
req = urllib.request.Request("http://127.0.0.1:8000/message", data=json.dumps({"text": a.text}, ensure_ascii=False).encode("utf-8"), headers={"Content-Type": "application/json"})
with urllib.request.urlopen(req, timeout=10) as r:
    print(r.read().decode())
