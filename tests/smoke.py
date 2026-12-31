"""Exercise an isolated instance using temporary media and state, never the user's library."""
from pathlib import Path
from subprocess import check_output
from tempfile import TemporaryDirectory
from time import monotonic, sleep
from urllib.error import HTTPError, URLError
from urllib.request import Request, urlopen
import os
import json
import sqlite3

cookie = ""


def command(*args):
    return check_output(args, text=True).strip()


def request(path, *, post=False, headers=None, status=200, data=None):
    global cookie
    headers = dict(headers or {})
    if cookie:
        headers["Cookie"] = cookie
    if data is not None:
        post = True
    if post:
        headers["X-Dim"] = "1"
    req = Request(origin + path, data=data.encode() if data is not None else None, headers=headers, method="POST" if post else "GET")
    try:
        response = urlopen(req, timeout=5)
    except HTTPError as error:
        response = error
    with response:
        assert response.status == status, (path, response.status)
        if "Set-Cookie" in response.headers:
            item = response.headers["Set-Cookie"]
            assert "httponly" in item.lower() and "samesite=strict" in item.lower()
            cookie = item.split(";")[0]
        return response.read(), response.headers


def wait_for(check):
    deadline = monotonic() + 30
    while monotonic() < deadline:
        try:
            value = check()
            if value:
                return value
        except (URLError, ConnectionError):
            pass
        sleep(0.2)
    raise TimeoutError(check)


def catalog():
    data, _ = request("/api/catalog")
    state, *items = data.decode().splitlines()
    if state == "1":
        return None
    assert state == "0"
    return [row.split("\t") for row in items]


def check_guest():
    session = json.loads(request("/api/session")[0])
    assert session["guests"] and not session["user"] and not session["admin"]
    rows = wait_for(catalog)
    assert all(row[11:14] == ["0", "0", "0"] for row in rows)
    ident = next(row[0] for row in rows if row[1] == "Movie & Friends")
    request("/api/users", status=401)
    for path in ["save/" + ident + "/1", "progress/" + ident + "/2", "scan", "users",
                 "find/" + ident, "match/" + ident, "toggle", "reset", "password"]:
        request("/api/" + path, post=True, status=401)
    assert request("/api/art/" + ident)[0].startswith(b"\xff\xd8")
    assert b"WEBVTT" in request("/api/captions/" + ident)[0]
    part, _ = request("/api/stream/" + ident, headers={"Range": "bytes=0-63"}, status=206)
    assert part == source.read_bytes()[:64]
    with sqlite3.connect(state / "dim.db") as db:
        assert not db.execute("SELECT 1 FROM history WHERE uid=0").fetchone()


def exercise():
    global origin, cookie
    wait_for(lambda: request("/health")[0] == b"ok")
    assert request("/app.wasm")[0].startswith(b"\x00asm")
    assert b"manifest.json" in request("/")[0]
    assert b"standalone" in request("/manifest.json")[0]
    assert b"/report.html" in request("/")[0]
    assert b"/launch.mp4" in request("/report.html")[0]
    assert request("/report.wasm")[0].startswith(b"\x00asm")
    assert request("/report.pdf")[0].startswith(b"%PDF")
    assert request("/report.typ")[1].get_content_type() == "text/plain"
    captions, headers = request("/launch.vtt")
    assert captions.startswith(b"WEBVTT") and headers.get_content_type() == "text/vtt"
    clip, headers = request("/launch.mp4", headers={"Range": "bytes=0-15"}, status=206)
    assert clip[4:8] == b"ftyp" and headers.get_content_type() == "video/mp4"
    assert json.loads(request("/api/session")[0])["setup"]
    request("/api/catalog", status=401)
    request("/api/stream/1", status=401)
    request("/api/dash/1/manifest.mpd", status=401)
    request("/api/setup", data="owner\nlong password\ninvalid", status=403)
    code = (state / "setup-code").read_text().strip()
    wait_for(lambda: (state / "1.jpg").exists())
    with sqlite3.connect(state / "dim.db") as db:
        db.execute("UPDATE media SET saved=1,delta=2 WHERE id=1")
    request("/api/setup", data="owner\nlong password\n" + code)
    assert not (state / "setup-code").exists()
    request("/api/setup", data="other\nlong password\n" + code, status=403)
    request("/api/users", data="viewer\nshort", status=400)
    request("/api/users", data="viewer\nanother password")
    assert len(json.loads(request("/api/users")[0])) == 2
    rows = wait_for(catalog)
    assert next(r for r in rows if r[0] == "1")[11:13] == ["1","2"]
    assert len(rows) == 2, rows
    film = next(row for row in rows if row[1] == "Movie & Friends")
    episode = next(row for row in rows if row[1] == "Test Show")
    assert episode[5:7] == ["1", "3"]
    assert film[2] == "2019" and int(film[8]) == 6
    ident = film[0]
    assert request("/api/art/" + ident)[0].startswith(b"\xff\xd8")
    assert b"WEBVTT" in request("/api/captions/" + ident)[0]
    assert b"Hello" in request("/api/captions/" + episode[0])[0]
    path = "/api/stream/" + ident
    content = source.read_bytes()
    assert request(path)[0] == content
    for spec, expected in [("17-109", content[17:110]), ("-64", content[-64:]),
                           ("123-", content[123:]), ("0-99999999", content)]:
        data, headers = request(path, headers={"Range": "bytes=" + spec}, status=206)
        assert data == expected and "Content-Range" in headers
    for spec in ["-0", "34-1", "0-1,4-5", "99999999-", "abc-"]:
        request(path, headers={"Range": "bytes=" + spec}, status=416)
    request("/api/stream/999999", status=404)
    request("/api/save/" + ident + "/1", post=True)
    request("/api/progress/" + ident + "/3", post=True)
    owner = cookie
    cookie = ""
    check_guest()
    request("/api/login", data="viewer\nincorrect", status=401)
    request("/api/login", data="viewer\nanother password")
    assert all(row[11:13] == ["0","0"] for row in catalog())
    request("/api/users", status=403)
    request("/api/scan", post=True, status=403)
    request("/api/find/" + ident, data="Movie", status=403)
    request("/api/password", data="viewer\nanother password\nupdated password")
    viewer, cookie = cookie, owner
    request("/api/toggle", data="viewer")
    cookie = viewer
    check_guest()
    request("/api/login", data="viewer\nupdated password", status=401)
    cookie = owner
    request("/api/toggle", data="viewer")
    request("/api/reset", data="viewer\nreplacement password")
    cookie = ""
    request("/api/login", data="viewer\nreplacement password")
    viewer = cookie
    request("/api/logout", post=True)
    cookie = viewer
    check_guest()
    cookie = owner
    command("docker", "restart", container)
    origin = "http://" + command("docker", "port", container, "8000/tcp")
    wait_for(lambda: request("/health")[0] == b"ok")
    rows = wait_for(catalog)
    assert next(row for row in rows if row[0] == ident)[11:13] == ["1", "3"]
    cookie = ""
    conversion = "/api/convert/" + ident
    request(conversion, post=True)
    wait_for(lambda: request(conversion)[0] == b"ready")
    assert request("/api/compatible/" + ident)[0][4:8] == b"ftyp"
    tracks = json.loads(request("/api/tracks/" + ident)[0])
    assert len(tracks["audio"]) == 2
    dash = "/api/dash/" + ident
    request(dash, post=True)
    wait_for(lambda: request(dash)[0] == b"ready")
    mpd = request(dash + "/manifest.mpd")[0]
    assert mpd.count(b"<Representation ") == 4
    for i in range(4):
        assert request(f"{dash}/init-{i}.mp4")[0][4:8] == b"ftyp"
        assert b"moof" in request(f"{dash}/chunk-{i}-1.m4s")[0]
    request(dash + "/complete", status=404)
    cookie = owner
    request("/api/scan", post=True, status=202)
    nested = shows / "New"
    nested.mkdir()
    added = nested / "New.avi"
    added.write_bytes(source.read_bytes())
    wait_for(lambda: len(catalog() or []) == 3)
    added.rename(nested / "Renamed.avi")
    wait_for(lambda: any(r[1] == "Renamed" for r in catalog() or []))
    source.unlink()
    wait_for(lambda: len(catalog() or []) == 2)
    request(path, status=404)
    print("Passed guest playback, accounts, migration, watcher, direct play, DASH, audio, conversion and PWA checks.")


os.chdir(Path(__file__).resolve().parents[1])
image = os.getenv("DIM_TEST_IMAGE", "dim-drive-dim")
with TemporaryDirectory() as work:
    state, media = Path(work, "state"), Path(work, "media")
    state.mkdir()
    media.mkdir()
    source = media / "Movie.2019.avi"
    command("ffmpeg", "-v", "error", "-f", "lavfi", "-i", "testsrc2=s=320x180:r=12:d=6",
            "-f", "lavfi", "-i", "sine=frequency=440:duration=6",
            "-f", "lavfi", "-i", "sine=frequency=880:duration=6",
            "-map", "0:v", "-map", "1:a", "-map", "2:a",
            "-c:a", "pcm_s16le", "-c:v", "mpeg4", str(source))
    source.with_suffix(".json").write_text('{"title":"Movie & Friends","genre":"Drama"}')
    source.with_suffix(".srt").write_text("1\n00:00:00,000 --> 00:00:02,000\nHello\n")
    shows = media / "Series"
    shows.mkdir()
    show = shows / "Test.Show.S01E03.avi"
    show.write_bytes(source.read_bytes())
    show.with_suffix(".vtt").write_text("WEBVTT\n\n00:00:00.000 --> 00:00:02.000\nHello\n")
    (media / "ignored.avi").symlink_to(show.relative_to(media))
    container = command("docker", "run", "--detach", "--init",
                        "--user", f"{os.getuid()}:{os.getgid()}", "-e", "DIM_SAMPLES=0", "-e", "DIM_GUESTS=1",
                        "-v", f"{state}:/state", "-v", f"{media}:/library:ro",
                        "-p", "127.0.0.1::8000", image)
    try:
        origin = "http://" + command("docker", "port", container, "8000/tcp")
        exercise()
    finally:
        command("docker", "rm", "-f", container)
