#!/usr/bin/env python3
"""Black-box test of the real HTTP/API code via tests/host_server."""
import json, subprocess, sys, time, urllib.request, os

PORT = int(os.environ.get("KBM_TEST_PORT", "18099"))
BASE = f"http://127.0.0.1:{PORT}"
here = os.path.dirname(os.path.abspath(__file__))
cfg_out = os.path.join(here, "host_config.ini")

def get(path):
    with urllib.request.urlopen(BASE + path, timeout=3) as r:
        return r.status, dict(r.headers), r.read()

def prof(pid):
    return api("/api/state?edit=" + pid)[1]["config"]["edit"]


def api(path):
    try:
        s, h, b = get(path)
    except urllib.error.HTTPError as e:
        s, h, b = e.code, dict(e.headers), e.read()
    return s, json.loads(b)

import tempfile, shutil
pdir = tempfile.mkdtemp(prefix="kbm_profiles_")
env = dict(os.environ, KBM_PROFILES_DIR=pdir)

def post(path, body):
    req = urllib.request.Request(BASE + path, data=body, method="POST", headers={"Content-Type": "text/plain"})
    try:
        with urllib.request.urlopen(req, timeout=3) as r:
            return r.status, json.loads(r.read())
    except urllib.error.HTTPError as e:
        b = e.read()
        try: return e.code, json.loads(b)
        except ValueError: return e.code, b

srv = subprocess.Popen([os.path.join(here, "host_server"), str(PORT), cfg_out], stdout=subprocess.PIPE, text=True, env=env)
try:
    assert "custom profiles loaded: 0" in srv.stdout.readline()
    assert "listening" in srv.stdout.readline()
    s, h, body = get("/")
    assert s == 200 and b"PS5 Control Hub" in body and h["Access-Control-Allow-Origin"] == "*"
    s, st = api("/api/state")
    assert s == 200 and st["runtime"]["title"] == "PPSA04289" and len(st["config"]["profiles"]) >= 7
    assert st["runtime"]["title_name"].lower() == "resident evil 2" and st["runtime"]["title_source"] == "game"
    assert st["runtime"]["auto_profile"] == "re2r" and st["config"]["edit"]["id"] == "re2r"
    assert all(set(p) >= {"id", "name", "kind", "conf", "mod"} and "actions" not in p for p in st["config"]["profiles"])
    assert "MOUSE1" in st["keys"] and "F12" not in st["keys"]
    assert st["runtime"]["profile"] == "re2r" and st["runtime"]["hz"] == 250
    assert st["runtime"]["pad"] == ""

    assert api("/api/profile?id=re2r&sens=14&invert_y=1&smooth_ms=999")[1]["ok"]
    p = prof("re2r")
    assert p["sens"] == 14 and p["invert_y"] == 1 and p["smooth_ms"] == 60

    # bind R (reload) onto aim slot 0 -> reload loses R
    s, r = api("/api/bind?profile=re2r&action=aim&slot=0&key=R")
    assert r["ok"] and r.get("moved_from") == "reload", r
    assert api("/api/bind?profile=re2r&action=aim&slot=0&key=F12")[1]["ok"] is False
    assert api("/api/bind?profile=nope&action=aim&slot=0&key=R")[1]["ok"] is False

    # capture flow (fake press of H)
    assert api("/api/capture?profile=requiem&action=heal&slot=1")[1]["ok"]
    for _ in range(30):
        cap = api("/api/state")[1]["runtime"]["capture"]
        if not cap["active"]: break
        time.sleep(0.1)
    assert cap["result"] == "H", cap
    heal = [a for a in prof("requiem")["actions"] if a["id"] == "heal"][0]
    assert heal["keys"] == ["Q", "H"], heal

    # title rules -> active profile switches
    assert api("/api/title?tid=PPSA04289&target=requiem")[1]["ok"]
    rt = api("/api/state")[1]["runtime"]
    assert rt["profile"] == "requiem" and rt["title_source"] == "rule" and rt["auto_profile"] == "re2r"
    assert api("/api/title?tid=PPSA04289&target=bogus")[1]["ok"] is False
    t = [x for x in api("/api/state")[1]["config"]["titles"] if x["tid"] == "PPSA04289"][0]
    assert t["name"].lower() == "resident evil 2" and t["target"] == "requiem"
    # lookup + profile_get
    lk = api("/api/lookup?tid=PPSA01923")[1]
    assert lk["known"] == 1 and lk["name"] == "Fortnite" and lk["native_suggested"] == 1 and lk["native"] == 0, lk
    assert api("/api/lookup?tid=CUSA04885")[1]["profile"] == "tps"
    g = api("/api/profile_get?id=elden_ring")[1]
    assert g["kind"] == "game" and g["conf"] == 3 and any(a["id"] == "ps" for a in g["actions"])
    assert api("/api/profile_get?id=nope")[1]["ok"] is False
    assert api("/api/global?auto_native=1")[1]["ok"] and api("/api/lookup?tid=PPSA01923")[1]["native"] == 1
    assert api("/api/global?auto_native=0")[1]["ok"]
    # language: system language (simulated es), override, back to auto
    st = api("/api/state")[1]
    assert st["config"]["lang"] == "auto" and st["runtime"]["sys_lang"] == "es" and st["runtime"]["lang"] == "es", st["runtime"]
    assert api("/api/global?lang=en")[1]["ok"]
    st = api("/api/state?edit=re2r")[1]
    assert st["config"]["lang"] == "en" and st["runtime"]["lang"] == "en"
    rl = [a for a in st["config"]["edit"]["actions"] if a["id"] == "reload"][0]
    assert rl["label"] == "Recargar" and rl["label_en"] == "Reload", rl
    assert [p for p in st["config"]["profiles"] if p["id"] == "generic"][0]["name_en"] == "Generic (all buttons)"
    # vehicle layers: a key only moves off actions that are active at the same time
    g = api("/api/state?edit=gta_trilogy_de")[1]["config"]["edit"]
    assert g["layers"] == 26 and {a["id"]: a["layer"] for a in g["actions"]}["accelerate"] == 1   # car|bike|air bits
    r = api("/api/bind?profile=gta_trilogy_de&action=car_fire&slot=1&key=Q")[1]
    assert r["ok"] and r.get("moved_from") == "look_left", r
    k = {a["id"]: a["keys"] for a in api("/api/state?edit=gta_trilogy_de")[1]["config"]["edit"]["actions"]}
    assert k["car_fire"] == ["MOUSE1", "Q"] and k["look_left"] == ["", ""] and k["swap_phone"][0] == "Q", k
    assert api("/api/reset?profile=gta_trilogy_de")[1]["ok"]
    # issue #6: an on-foot key still moves off the all-modes action, a vehicle key can share it
    r = api("/api/bind?profile=gta6&action=move_up&slot=1&key=MOUSE2")[1]
    assert r["ok"] and r.get("moved_from") == "aim", r
    assert api("/api/bind?profile=gta6&action=veh_holster&slot=1&key=")[1]["ok"]
    r = api("/api/bind?profile=gta6&action=veh_accel&slot=1&key=MOUSE2")[1]
    assert r["ok"] and "moved_from" not in r and r.get("shared_with") == "move_up", r
    k = {a["id"]: a["keys"] for a in api("/api/state?edit=gta6")[1]["config"]["edit"]["actions"]}
    assert k["move_up"][1] == "MOUSE2" and k["veh_accel"][1] == "MOUSE2", k
    r = api("/api/bind?profile=gta6&action=veh_brake&slot=1&key=MOUSE2")[1]
    assert r["ok"] and r.get("moved_from") == "veh_accel", r          # same mode still competes
    assert api("/api/reset?profile=gta6")[1]["ok"]
    # issue #1: Create (Share) can be bound in every profile
    for pid in ("generic", "gta6", "re2r"):
        acts = {a["id"]: a for a in api("/api/state?edit=" + pid)[1]["config"]["edit"]["actions"]}
        assert "create" in acts and acts["create"]["keys"] == ["", ""], (pid, acts.get("create"))
    assert api("/api/bind?profile=generic&action=create&slot=0&key=P")[1]["ok"]
    assert api("/api/reset?profile=generic")[1]["ok"]
    # manual mode switch only for profiles with a vehicle mode (current title: RE2 -> none)
    assert api("/api/layer?l=1")[1]["ok"] is False
    assert api("/api/global?notify_mode=1")[1]["ok"] and api("/api/state")[1]["config"]["notify_mode"] == 1
    g5 = api("/api/state?edit=gta5")[1]["config"]["edit"]
    assert g5["layers"] == 26 and any(a["id"] == "veh_fire" and a["out"] == "L1+R1" and a["layer"] == 1 for a in g5["actions"])
    assert api("/api/global?lang=bogus")[1]["ok"] and api("/api/state")[1]["config"]["lang"] == "auto"
    assert api("/api/global?inject_hz=120&auto_activate=0&default_profile=generic")[1]["ok"]
    c = api("/api/state")[1]["config"]
    assert c["inject_hz"] == 120 and c["effective_hz"] == 120 and c["auto_activate"] == 0 and c["default_profile"] == "generic"
    assert api("/api/global?idle_exit_min=30")[1]["ok"] and api("/api/state")[1]["config"]["idle_exit_min"] == 30
    assert api("/api/global?idle_exit_min=-5")[1]["ok"] and api("/api/state")[1]["config"]["idle_exit_min"] == 0
    assert api("/api/state")[1]["config"]["open_settings_on_launch"] == 1
    assert api("/api/global?open_settings_on_launch=0")[1]["ok"] and api("/api/state")[1]["config"]["open_settings_on_launch"] == 0
    assert api("/api/global?open_settings_on_launch=1")[1]["ok"]
    assert api("/api/profile?id=requiem&ads_pct=220&curve=40&deadzone=24")[1]["ok"]
    rq = prof("requiem")
    assert rq["curve"] == 40 and rq["deadzone"] == 24 and "zona muerta" in rq["tips"] and "dead zone" in rq["tips_en"], rq
    assert api("/api/profile?id=requiem&curve=500")[1]["ok"] and prof("requiem")["curve"] == 100
    assert api("/api/profile?id=requiem&curve=40")[1]["ok"]
    rq = prof("requiem")
    assert rq["ads_pct"] == 220
    assert prof("re2r")["ads_pct"] == 100
    assert api("/api/global?pointer_sens=99")[1]["ok"] and api("/api/state")[1]["config"]["pointer_sens"] == 50
    assert api("/api/pointer?on=1")[1]["ok"] and api("/api/state")[1]["runtime"]["pointer_mode"] == 1
    assert api("/api/pointer?on=0")[1]["ok"] and api("/api/state")[1]["runtime"]["pointer_mode"] == 0
    # GTA VI extras: setting, stick mode, runtime fields
    st = api("/api/state")[1]
    assert st["config"]["game_hooks"] == 1 and st["runtime"]["gta6"] in ("off", "active") and st["runtime"]["stick_mode"] == 0
    assert api("/api/global?game_hooks=0")[1]["ok"] and api("/api/state")[1]["config"]["game_hooks"] == 0
    assert api("/api/global?game_hooks=1")[1]["ok"] and api("/api/state")[1]["config"]["game_hooks"] == 1
    assert api("/api/stick?on=1")[1]["ok"] and api("/api/state")[1]["runtime"]["stick_mode"] == 1
    assert api("/api/stick?on=0")[1]["ok"] and api("/api/state")[1]["runtime"]["stick_mode"] == 0
    assert api("/api/pause?on=1")[1]["ok"] and api("/api/state")[1]["runtime"]["paused"] == 1
    assert api("/api/pause?on=0")[1]["ok"] and api("/api/state")[1]["runtime"]["paused"] == 0
    # v0.20 F12 toggle mode: setting, runtime fields, web activation
    st = api("/api/state")[1]
    assert st["config"]["f12_toggle"] == 0 and st["runtime"]["f12_toggle"] == 0 and st["runtime"]["launched_by"] == ""
    assert api("/api/global?f12_toggle=1")[1]["ok"] and api("/api/state")[1]["config"]["f12_toggle"] == 1
    assert api("/api/global?f12_toggle=0")[1]["ok"] and api("/api/state")[1]["config"]["f12_toggle"] == 0
    # issue #8: keyboard and mouse from a PC over a WebSocket
    import base64, socket as _s
    page = urllib.request.urlopen(BASE + "/play", timeout=3).read().decode()
    assert "ws://" in page and ":8100/" in page
    def ws_open():
        k = _s.create_connection(("127.0.0.1", PORT + 1000), timeout=3)
        k.sendall(b"GET / HTTP/1.1\r\nHost: x\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
                  b"Sec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\nSec-WebSocket-Version: 13\r\n\r\n")
        return k, k.recv(512).decode()
    k, hs = ws_open(); k.close()
    assert hs.startswith("HTTP/1.1 403"), hs                       # off by default
    assert api("/api/global?lan_input=1")[1]["ok"] and api("/api/state")[1]["config"]["lan_input"] == 1
    k, hs = ws_open()
    assert hs.startswith("HTTP/1.1 101") and "s3pPLMBiTxaQ9kYGzzhZRbK+xOo=" in hs, hs
    def frame(p):
        m = b"\x01\x02\x03\x04"
        return bytes([0x82, 0x80 | len(p)]) + m + bytes(b ^ m[i % 4] for i, b in enumerate(p))
    k.sendall(frame(b"K\x02\x00\x1a\x00\x00\x00\x00\x00") + frame(b"M\x01\x05\x00\xfb\xff\x00") + frame(b"P"))
    for _ in range(50):
        r = api("/api/state")[1]["runtime"]
        if r["lan_reports"] >= 2: break
        time.sleep(0.05)
    assert r["lan_reports"] == 2 and r["lan_peer"] == "127.0.0.1", r
    k.sendall(bytes([0x88, 0x80]) + b"\0\0\0\0"); k.close()
    for _ in range(50):
        if api("/api/state")[1]["runtime"]["lan_peer"] == "": break
        time.sleep(0.05)
    assert api("/api/state")[1]["runtime"]["lan_peer"] == ""
    assert api("/api/global?lan_input=0")[1]["ok"]
    st = api("/api/state")[1]
    assert st["config"]["ds_auto_off"] == 0 and st["runtime"]["ds_seen"] == 0 and st["runtime"]["ds_off"] == 0
    assert api("/api/global?ds_auto_off=1")[1]["ok"] and api("/api/state")[1]["config"]["ds_auto_off"] == 1
    assert api("/api/global?ds_auto_off=0")[1]["ok"] and api("/api/state")[1]["config"]["ds_auto_off"] == 0
    assert api("/api/activate")[1]["ok"] and api("/api/state")[1]["runtime"]["status"] == "active"
    # steering wheel settings (clamped), runtime fields present
    c = api("/api/state")[1]["config"]
    assert c["wheel_ffb"] == 1 and c["wheel_spring"] == 40 and c["wheel_car"] == 720 and c["wheel_bike"] == 180 and c["wheel_adz"] == 25
    assert api("/api/global?wheel_car=2000&wheel_bike=10&wheel_adz=99&wheel_spring=70&wheel_ffb=0&wheel_reverse=0")[1]["ok"]
    c = api("/api/state")[1]["config"]
    assert c["wheel_car"] == 1080 and c["wheel_bike"] == 40 and c["wheel_adz"] == 50 and c["wheel_spring"] == 70 and c["wheel_ffb"] == 0 and c["wheel_reverse"] == 0
    assert api("/api/global?wheel_car=720&wheel_bike=180&wheel_adz=25&wheel_spring=40&wheel_ffb=1&wheel_reverse=1")[1]["ok"]
    assert api("/api/state")[1]["runtime"]["wheel"] == 0
    assert api("/api/bind?profile=re2r&action=aim&slot=1&key=F9")[1]["ok"] is False
    assert api("/api/bind?profile=re2r&action=aim&slot=1&key=F11")[1]["ok"] is False
    assert api("/api/bind?profile=re2r&action=aim&slot=1&key=F10")[1]["ok"] is False
    assert api("/api/autostart?on=1")[1]["ok"] and api("/api/state")[1]["runtime"]["autostart_on"] == 1
    assert api("/api/autostart?on=0")[1]["ok"] and api("/api/state")[1]["runtime"]["autostart_on"] == 0
    assert api("/api/reset?profile=re2r")[1]["ok"]
    assert prof("re2r")["sens"] == 8 and prof("re2r")["mod"] == 0
    assert api("/api/nothing")[0] == 404

    ini = open(cfg_out).read()
    assert "notify_mode=1" in ini and "curve=40" in ini and "deadzone=24" in ini
    assert "f12_toggle=0" in ini and "ds_auto_off=0" in ini and "lan_input=0" in ini
    assert "lang=auto" in ini and "idle_exit_min=0" in ini and "ads_pct=220" in ini and "pointer_sens=50" in ini and "game_hooks=1" in ini and "wheel_car=720" in ini
    assert "PPSA04289=requiem" in ini and "[profile.re2r]" not in ini and "[profile.requiem]" in ini and "[profile.elden_ring]" not in ini and "key.heal=Q,H" in ini and "inject_hz=120" in ini

    # custom profiles: export a built-in, change it, import it back; import a new one; delete
    s, h, raw = get("/api/export?id=gta5")
    ex = json.loads(raw)
    assert s == 200 and ex["format"] == "ps5-kbm-profile" and ex["id"] == "gta5" and ex["no_auto_move"] is True
    assert any(a["ps5"] == "TRIANGLE+MODE_TOGGLE" and a["pc"][0] == "F" for a in ex["actions"]), ex["actions"]
    for pid in [p["id"] for p in api("/api/state")[1]["config"]["profiles"]]:
        s, h, raw = get("/api/export?id=" + pid)
        assert s == 200 and json.loads(raw)["id"] == pid
    ex["sens"] = 31
    ex["name"] = "GTA V (mío)"
    s, r = post("/api/import", json.dumps(ex, ensure_ascii=False).encode())
    assert s == 200 and r["ok"] and r["id"] == "gta5", r
    g = prof("gta5")
    assert g["sens"] == 31 and g["custom"] == 1 and g["overrides"] == 1 and g["mod"] == 0 and g["name"] == "GTA V (mío)"
    new = {"id": "my_game", "name": "Mi juego", "title_ids": ["PPSA04289"],
           "actions": [{"id": "jump", "label": "Saltar", "label_en": "Jump", "ps5": "CROSS", "pc": ["SPACE"]}]}
    s, r = post("/api/import", json.dumps(new).encode())
    assert r["ok"] and r["id"] == "my_game"
    assert api("/api/title?tid=PPSA04289&target=")[1]["ok"]          # drop the rule so the Title ID applies
    rt = api("/api/state")[1]["runtime"]
    assert rt["profile"] == "my_game" and rt["title_source"] == "custom", rt
    mg = prof("my_game")
    assert [a["id"] for a in mg["actions"]] == ["move_up", "move_down", "move_left", "move_right", "jump", "ps"] and mg["title_ids"] == ["PPSA04289"]
    assert sorted(os.listdir(pdir)) == ["gta5.json", "my_game.json"]
    assert json.load(open(os.path.join(pdir, "my_game.json")))["actions"][4]["label_en"] == "Jump"
    s, r = post("/api/import", b'{"id":"x","actions":[{"ps5":"CROSS","pc":["F10"]}]}')
    assert s == 400 and not r["ok"] and "reserved" in r["error"]
    s, r = post("/api/import", b"{" + b" " * 40000 + b"}")
    assert s == 413
    s, r = post("/api/state", b"{}")
    assert s == 404
    assert api("/api/delete_profile?id=re2r")[1]["ok"] is False      # built-in, not custom
    assert api("/api/delete_profile?id=gta5")[1]["ok"]
    g = prof("gta5")
    assert g["custom"] == 0 and g["sens"] != 31 and sorted(os.listdir(pdir)) == ["my_game.json"]
    assert api("/api/bind?profile=my_game&action=jump&slot=1&key=J")[1]["ok"]

    assert api("/api/retake")[1]["ok"]
    # v0.27 GTA VI gear finder page + download
    s, h, raw = get("/gearscan?do=start")
    assert s == 200 and b"url=/gearscan" in raw and b"<b>ON</b>" in raw and b"class 0a2df1d8" in raw
    s, h, raw = get("/gearscan")
    assert s == 200 and b"content='2'" in raw and b"snapshots: <b>7</b>" in raw
    s, h, raw = get("/gearscan.bin")
    assert s == 200 and raw == b"GSC1test" and "attachment" in h["Content-Disposition"]
    s, h, raw = get("/gearscan?do=stop")
    assert b"<b>off</b>" in raw
    os.remove("gearscan_host.bin")
    s, h, raw = get("/api/diag")
    rep = raw.decode()
    assert s == 200 and h["Content-Type"].startswith("text/plain") and rep.startswith("=== PS5 Control Hub diagnostics ===")
    assert "--- config.ini ---" in rep and "[global]" in rep and "my_game (new, 6 actions) PPSA04289" in rep and "firmware: host test" in rep
    # robustness: garbage requests must not kill the server
    import socket
    for junk in [b"\x00\xff\xfe\r\n\r\n", b"GET\r\n\r\n", b"POST / HTTP/1.1\r\n\r\n", b"GET /api/bind?" + b"a=" * 3000 + b" HTTP/1.0\r\n\r\n"]:
        k = socket.create_connection(("127.0.0.1", PORT), timeout=3); k.sendall(junk)
        try: k.recv(4096)
        except Exception: pass
        k.close()
    assert api("/api/state")[0] == 200

    assert api("/api/stop")[1]["ok"]
    srv.wait(timeout=5)
    assert "retakes=1" in srv.stdout.read()
    # restart: the custom profile file is loaded again
    srv = subprocess.Popen([os.path.join(here, "host_server"), str(PORT), "-", "PPSA04289"], stdout=subprocess.PIPE, text=True, env=env)
    assert "custom profiles loaded: 1" in srv.stdout.readline()
    assert "listening" in srv.stdout.readline()
    assert api("/api/state")[1]["runtime"]["profile"] == "my_game"
    assert api("/api/stop")[1]["ok"]
    srv.wait(timeout=5)
    print("PASS: HTTP API (state, profile, bind+move, capture, titles, global, idle, autostart, reset, custom profiles export/import/delete, 404, junk, stop, INI persisted)")
finally:
    if srv.poll() is None: srv.kill()
    shutil.rmtree(pdir, ignore_errors=True)
