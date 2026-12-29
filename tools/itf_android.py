#!/usr/bin/env python3
"""itf_android.py – Android-Werkzeuge für das Setup (nur Linux).

Prüft JDK, Android-Pakete, Lizenzvermerk und SDL3-Quelle für den Bau der
Android-APK aus dem PC-Setup (docs/superpowers/specs/2026-12-09-setup-apk-design.md).
Die vier Android-Pakete werden direkt von dl.google.com geladen (kein
sdkmanager), mit fester URL, Größe und Prüfsumme.

Aufruf:
  tools/itf_android.py check
  tools/itf_android.py fetch android|sdl3
  tools/itf_android.py license                 Lizenztext (Zeile event=license mit text, sha1)
  tools/itf_android.py accept-license --sha1 H nimmt an, wenn H zum aktuellen Text passt
  tools/itf_android.py build [--itf1996 DISC] [--itf2000 DISC] [--jobs N] [--skip-hash-check]
                       APK der genannten Spiele, ohne Angabe der eingerichteten
                       (play/games/<id>/disc.cfg), nur arm64-v8a, nach
                       play/android/ITF-Collection.apk
  tools/itf_android.py devices                 Geräte (event=device mit serial, name, state, hint)
  tools/itf_android.py push --serial S         APK in den Ordner Download kopieren
  tools/itf_android.py install --serial S      adb install -r der APK

Ausgabe: JSON-Zeilen wie tools/itf_tools.py (missing, error, result).
Exit-Codes: 0 ok, 1 es fehlt etwas bzw. Fehler, 2 Aufruffehler.
"""
from __future__ import annotations

import hashlib
import http.client
import json
import os
import posixpath
import re
import shutil
import stat
import subprocess
import sys
import tarfile
import time
import urllib.request
import xml.etree.ElementTree as ET
import zipfile
from dataclasses import asdict, dataclass
from pathlib import Path
from typing import Callable, Mapping, TextIO

sys.path.insert(0, str(Path(__file__).resolve().parent))
from itf_tools import (CHUNK, INSTALL, Download, OS_RELEASE, PROGRESS_INTERVAL, TIMEOUT, Missing, ToolError,  # noqa: E402
                       UsageError, _remove, _unsafe_entry, package_manager, sdl3_source)

ROOT = Path(__file__).resolve().parent.parent
URL_BASE = "https://dl.google.com/android/repository/"
MIN_JDK = 17
JDK_PACKAGES = {"dnf": "java-21-openjdk-devel", "apt": "openjdk-21-jdk", "pacman": "jdk21-openjdk"}


@dataclass(frozen=True)
class Package:
    id: str
    file: str
    size: int
    sha1: str
    sha256: str  # eigene Prüfsumme (Download 2026-12-10, SHA-1 passte)
    target: str  # Ordner relativ zur SDK-Wurzel


# Aus repository2-3.xml (2026-12-09). Reihenfolge = Ladereihenfolge (klein zuerst).
ANDROID_PACKAGES: dict[str, Package] = {p.id: p for p in (
    Package("platform-tools", "platform-tools_r37.0.3-linux.zip", 9571024,
            "e1579b288a7ae4e9bc28dedec6a154d78b3c04ed",
            "214548146cadb2ca3508143d8a1d4be4c59de5bb837253e3ede89ed74cf450d1", "platform-tools"),
    Package("platform", "platform-36_r02.zip", 65878410,
            "2c1a80dd4d9f7d0e6dd336ec603d9b5c55a6f576",
            "37607369a28c5b640b3a7998868d45898ebcb777565a0e85f9acf36f29631d2e", "platforms/android-36"),
    Package("build-tools", "build-tools_r36.1_linux.zip", 64195204,
            "936a0d6bd5ae3e2118a7567dddbc95ff67ed46e9",
            "a7b5889e4a79fcf3b0976bef40d401f4240fb1eed891d9d91169da1111e11d78", "build-tools/36.1.0"),
    Package("ndk", "android-ndk-r28c-linux.zip", 722261334,
            "a7b54a5de87fecd125a17d54f73c446199e72a64",
            "dfb20d396df28ca02a8c708314b814a4d961dc9074f9a161932746f815aa552f", "ndk/28.2.13676358"),
)}
# Datei je Ziel, an der ein vollständig entpacktes Paket erkannt wird.
MARKERS = {
    "platform-tools": "adb",
    "platform": "android.jar",
    "build-tools": "apksigner",
    "ndk": "build/cmake/android.toolchain.cmake",
}
LICENSE_ID = "android-sdk-license"
GAMES = ("itf1996", "itf2000")
KEY_ALIAS = "itf"
KEY_PASS = "itfcollection"  # schützt nur die Datei; signieren kann, wer sie hat
# Platz je Spiel für build-release-android-arm64 (gemessen 716 MB / 1,1 GB) und APK/Stage.
ANDROID_BUILD_BYTES = {"itf1996": 750_000_000, "itf2000": 1_150_000_000}
APK_EXTRA_BYTES = 300_000_000
NAMES = {
    "jdk": f"Java (JDK {MIN_JDK} oder neuer)",
    "android-license": "Android-SDK-Lizenz (noch nicht angenommen)",
    "android-sdk": "Android-Werkzeuge (Plattform 36, build-tools 36.1.0, NDK r28c, platform-tools)",
}


def own_sdk(root: Path) -> Path:
    return root / ".tools" / "android"


def sdk_complete(sdk: Path) -> bool:
    return all((sdk / ANDROID_PACKAGES[pid].target / m).is_file() for pid, m in MARKERS.items())


def sdk_dir(root: Path, env: Mapping[str, str]) -> tuple[Path, bool]:
    """(SDK-Wurzel, eigenes .tools/android?). Ein System-SDK zählt nur vollständig."""
    candidates = []
    if env.get("ANDROID_HOME"):
        candidates.append(Path(env["ANDROID_HOME"]))
    if env.get("HOME"):
        candidates.append(Path(env["HOME"]) / "Android" / "Sdk")
    for c in candidates:
        if sdk_complete(c):
            return c, False
    return own_sdk(root), True


def license_accepted(sdk: Path) -> bool:
    try:
        text = (sdk / "licenses" / LICENSE_ID).read_text(encoding="utf-8")
    except OSError:
        return False
    return re.fullmatch(r"[0-9a-f]{40}", text.strip().splitlines()[0] if text.strip() else "") is not None


def find_java_tool(name: str, env: Mapping[str, str]) -> str | None:
    """JDK-Werkzeug aus JAVA_HOME/bin, sonst aus dem PATH."""
    if env.get("JAVA_HOME"):
        cand = Path(env["JAVA_HOME"]) / "bin" / name
        if cand.is_file():
            return str(cand)
    return shutil.which(name, path=env.get("PATH", ""))


def jdk_version(env: Mapping[str, str]) -> int | None:
    exe = find_java_tool("javac", env)
    if not exe:
        return None
    try:
        r = subprocess.run([exe, "-version"], env=dict(env), stdin=subprocess.DEVNULL, capture_output=True,
                           text=True, timeout=30)
    except (OSError, subprocess.SubprocessError):
        return None
    m = re.search(r"javac (\d+)(?:\.(\d+))?", r.stdout + r.stderr)
    if not m:
        return None
    major = int(m.group(1))
    return int(m.group(2)) if major == 1 and m.group(2) else major  # javac 1.8 → 8


def sdl3_dir(root: Path, env: Mapping[str, str]) -> Path | None:
    if env.get("PSX_SDL3_SOURCE_DIR"):
        return Path(env["PSX_SDL3_SOURCE_DIR"])
    source = sdl3_source(root)
    if source is None:
        return None
    name = source[0].removesuffix(".tar.gz").removesuffix(".zip")
    own = root / ".tools" / "src" / name
    # Standardort von build_all.py: dort liegt sie nach einem Bau aus dem Repo.
    cache = Path(env.get("HOME", "/nonexistent")) / ".cache" / "itf-collection" / "src" / name
    if not (own / "CMakeLists.txt").is_file() and (cache / "CMakeLists.txt").is_file():
        return cache
    return own


def mb(n: int) -> str:
    return f"{round(n / 1e6)} MB"


def check(root: Path, env: Mapping[str, str], *, os_release: Path | None = None) -> list[Missing]:
    missing: list[Missing] = []
    manager = package_manager(os_release or OS_RELEASE)
    found = jdk_version(env)
    if found is None or found < MIN_JDK:
        name = NAMES["jdk"] + (f" (gefunden: {found})" if found is not None else "")
        hint = (f"{INSTALL[manager]} {JDK_PACKAGES[manager]}" if manager
                else f"Bitte ein JDK ab Version {MIN_JDK} mit der Paketverwaltung installieren")
        missing.append(Missing(id="jdk", name=name, blocking=True, hint=hint))
    sdk, own = sdk_dir(root, env)
    if own and not sdk_complete(sdk):
        if not license_accepted(sdk):
            missing.append(Missing(id="android-license", name=NAMES["android-license"], blocking=True,
                                   hint="Der Lizenztext wird vor dem Herunterladen angezeigt"))
        total = sum(p.size for p in ANDROID_PACKAGES.values())
        listing = ", ".join(f"{p.file} ({mb(p.size)})" for p in ANDROID_PACKAGES.values())
        missing.append(Missing(id="android-sdk", name=NAMES["android-sdk"], blocking=True,
                               hint=f"Download {mb(total)} von dl.google.com nach {sdk}: {listing}",
                               download=Download(url=URL_BASE, size=total, sha256="")))
    sdl = sdl3_dir(root, env)
    if sdl is None or not (sdl / "CMakeLists.txt").is_file():
        source = sdl3_source(root)
        missing.append(Missing(id="sdl3-source", name="SDL3-Quelle" + (f" ({source[0]})" if source else ""),
                               blocking=True, hint=f"Wird nach {sdl} entpackt" if sdl else "Manifest fehlt",
                               download=source[1] if source else None))
    return missing


# ---- Lizenz -----------------------------------------------------------------

REPO_XML = URL_BASE + "repository2-3.xml"


def license_text(env: Mapping[str, str]) -> str:
    """Text von android-sdk-license aus Googles Paketliste."""
    url = env.get("ITF_ANDROID_REPO_XML_OVERRIDE") or REPO_XML
    try:
        with urllib.request.urlopen(url, timeout=TIMEOUT) as response:
            data = response.read()
        root = ET.fromstring(data)
    except (OSError, ValueError, http.client.HTTPException, ET.ParseError) as e:
        reason = getattr(e, "reason", None) or e
        raise ToolError(f"Lizenztext nicht ladbar: {reason}") from e
    for el in root.iter("license"):
        if el.get("id") == LICENSE_ID and el.text and el.text.strip():
            return el.text.strip()
    raise ToolError("Lizenztext nicht gefunden (android-sdk-license)")


def license_sha1(text: str) -> str:
    return hashlib.sha1(text.strip().encode("utf-8")).hexdigest()


def accept_license(sdk: Path, text: str) -> None:
    """Vermerkt die Annahme (SHA-1 des angezeigten Texts)."""
    target = sdk / "licenses" / LICENSE_ID
    try:
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_text(license_sha1(text) + "\n", encoding="utf-8")
    except OSError as e:
        raise ToolError(f"Lizenzvermerk nicht schreibbar: {e}") from e


# ---- Laden und Entpacken -----------------------------------------------------

class Cancelled(ToolError):
    pass


def _download_hashes(url: str, part: Path, size: int, progress: Callable[[int, int], None],
                     cancel: Callable[[], bool]) -> tuple[str, str]:
    """Lädt url nach part; liefert (SHA-1, SHA-256)."""
    sha1, sha256 = hashlib.sha1(), hashlib.sha256()
    try:
        with urllib.request.urlopen(url, timeout=TIMEOUT) as response, open(part, "wb") as out:
            done, last = 0, 0.0
            while True:
                if cancel():
                    raise Cancelled("Download abgebrochen")
                chunk = response.read(CHUNK)
                if not chunk:
                    break
                out.write(chunk)
                sha1.update(chunk)
                sha256.update(chunk)
                done += len(chunk)
                now = time.monotonic()
                if now - last >= PROGRESS_INTERVAL:
                    last = now
                    progress(done, max(size, done))
            progress(done, max(size, done))
    except (OSError, ValueError, http.client.HTTPException) as e:
        reason = getattr(e, "reason", None) or e
        raise ToolError(f"Download fehlgeschlagen: {reason}") from e
    return sha1.hexdigest(), sha256.hexdigest()


def _strip_top(names: list[str]) -> str:
    """Gemeinsame oberste Ebene aller Einträge (mit „/“) oder ""."""
    tops = {n.split("/", 1)[0] for n in names if n}
    if len(tops) == 1 and all("/" in n for n in names if n):
        return tops.pop() + "/"
    return ""


def _unsafe_link(rel: str, target: str) -> bool:
    if target.startswith("/") or "\\" in target:
        return True
    joined = posixpath.normpath(posixpath.join(posixpath.dirname(rel), target))
    return joined == ".." or joined.startswith("../")


def _extract_zip(archive: Path, dest: Path, cancel: Callable[[], bool]) -> None:
    """Entpackt ohne oberste Ebene nach dest, mit Rechten und Symlinks aus dem ZIP."""
    try:
        with zipfile.ZipFile(archive) as zf:
            infos = zf.infolist()
            for info in infos:
                if _unsafe_entry(info.filename):
                    raise ToolError(f"Paket unbrauchbar: unsicherer Pfad im Archiv ({info.filename})")
            prefix = _strip_top([i.filename for i in infos])
            dest.mkdir(parents=True)
            for info in infos:
                if cancel():
                    raise Cancelled("Entpacken abgebrochen")
                rel = info.filename[len(prefix):]
                if not rel:
                    continue
                target = dest / rel
                mode = info.external_attr >> 16
                if info.is_dir():
                    target.mkdir(parents=True, exist_ok=True)
                    continue
                target.parent.mkdir(parents=True, exist_ok=True)
                if stat.S_ISLNK(mode):
                    link = zf.read(info).decode("utf-8")
                    if _unsafe_link(rel, link):
                        raise ToolError(f"Paket unbrauchbar: unsicherer Link im Archiv ({info.filename})")
                    os.symlink(link, target)
                    continue
                with zf.open(info) as src, open(target, "wb") as out:
                    shutil.copyfileobj(src, out, CHUNK)
                if mode & 0o777:
                    os.chmod(target, mode & 0o777)
    except (zipfile.BadZipFile, zipfile.LargeZipFile, EOFError, NotImplementedError) as e:
        raise ToolError(f"Paket unbrauchbar: Entpacken fehlgeschlagen ({e})") from e
    except OSError as e:
        raise ToolError(f"Entpacken fehlgeschlagen: {e}") from e


def package_url(p: Package, env: Mapping[str, str]) -> str:
    return (env.get("ITF_ANDROID_URL_BASE_OVERRIDE") or URL_BASE) + p.file


def _check_hashes(name: str, got: tuple[str, str], sha1: str, sha256: str, env: Mapping[str, str]) -> None:
    if env.get("ITF_ANDROID_SHA_SKIP") == "1":
        return  # nur Tests mit eigenen Paketen
    if (sha1 and got[0] != sha1) or (sha256 and got[1] != sha256):
        raise ToolError(f"{name}: Prüfsumme passt nicht (Download beschädigt)")


def fetch_android(sdk: Path, progress: Callable[[str, int, int], None], cancel: Callable[[], bool],
                  env: Mapping[str, str] = os.environ) -> None:
    """Lädt die fehlenden Pakete nach sdk (.tools/android). Ein Ziel gilt erst
    als vorhanden, wenn es vollständig entpackt und umbenannt ist."""
    download = sdk.parent / "download"
    _remove(download)
    for p in ANDROID_PACKAGES.values():
        _remove((sdk / p.target).with_name(Path(p.target).name + ".new"))
    for p in ANDROID_PACKAGES.values():
        target = sdk / p.target
        if (target / MARKERS[p.id]).is_file():
            continue
        new = target.with_name(target.name + ".new")
        part = download / (p.file + ".part")
        progress(p.id, 0, p.size)
        try:
            download.mkdir(parents=True, exist_ok=True)
            got = _download_hashes(package_url(p, env), part, p.size,
                                   lambda d, t, pid=p.id: progress(pid, d, t), cancel)
            _check_hashes(p.file, got, p.sha1, p.sha256, env)
            _extract_zip(part, new, cancel)
            if not (new / MARKERS[p.id]).is_file():
                raise ToolError(f"{p.file}: Paket unvollständig ({MARKERS[p.id]} fehlt)")
            _remove(target)
            os.rename(new, target)
        except OSError as e:
            raise ToolError(f"{p.file}: {e}") from e
        finally:
            _remove(part)
            _remove(new)
            try:
                download.rmdir()
            except OSError:
                pass


def fetch_sdl3(root: Path, progress: Callable[[int, int], None], env: Mapping[str, str] = os.environ) -> Path:
    """Lädt die SDL3-Quelle laut psxrecomp-Manifest nach .tools/src/<name>."""
    source = sdl3_source(root)
    if source is None:
        raise ToolError("SDL3 fehlt im psxrecomp-Manifest")
    filename, dl = source
    dest = sdl3_dir(root, {})
    if (dest / "CMakeLists.txt").is_file():
        return dest
    url = (env["ITF_ANDROID_URL_BASE_OVERRIDE"] + filename) if env.get("ITF_ANDROID_URL_BASE_OVERRIDE") else dl.url
    download = root / ".tools" / "download"
    part = download / (filename + ".part")
    new = dest.with_name(dest.name + ".new")
    _remove(new)
    try:
        download.mkdir(parents=True, exist_ok=True)
        got = _download_hashes(url, part, dl.size, progress, lambda: False)
        _check_hashes(filename, got, "", dl.sha256, env)
        with tarfile.open(part) as t:
            members = t.getmembers()
            for m in members:
                if _unsafe_entry(m.name) or (m.issym() and _unsafe_link(m.name, m.linkname)) or m.islnk():
                    raise ToolError(f"SDL3-Quelle unbrauchbar: unsicherer Eintrag ({m.name})")
            prefix = _strip_top([m.name + ("/" if m.isdir() else "") for m in members])
            new.mkdir(parents=True)
            for m in members:
                if not m.name.startswith(prefix.rstrip("/")) or m.name == prefix.rstrip("/"):
                    continue
                m.name = m.name[len(prefix):]
                t.extract(m, new, set_attrs=False)
        if not (new / "CMakeLists.txt").is_file():
            raise ToolError("SDL3-Quelle unvollständig (CMakeLists.txt fehlt)")
        _remove(dest)
        os.rename(new, dest)
    except (OSError, tarfile.TarError) as e:
        raise ToolError(f"SDL3-Quelle: {e}") from e
    finally:
        _remove(part)
        _remove(new)
        try:
            download.rmdir()
        except OSError:
            pass
    return dest


# ---- Bauen ------------------------------------------------------------------

def setup_games(root: Path) -> list[tuple[str, Path | None]]:
    """Am PC eingerichtete Spiele mit ihrer Disc (None, wenn die Datei fehlt)."""
    games: list[tuple[str, Path | None]] = []
    for gid in GAMES:
        try:
            first = (root / "play" / "games" / gid / "disc.cfg").read_text(encoding="utf-8").splitlines()
        except OSError:
            continue
        disc = Path(first[0].strip()) if first and first[0].strip() else None
        games.append((gid, disc if disc is not None and disc.is_file() else None))
    return games


def ensure_keystore(root: Path, env: Mapping[str, str]) -> Path:
    """play/android/itf.keystore; wird nur angelegt, wenn er fehlt."""
    ks = root / "play" / "android" / "itf.keystore"
    if ks.is_file():
        return ks
    keytool = find_java_tool("keytool", env)
    if not keytool:
        raise ToolError("keytool fehlt (JDK)")
    new = ks.with_name(ks.name + ".new")
    try:
        ks.parent.mkdir(parents=True, exist_ok=True)
        _remove(new)
        r = subprocess.run([keytool, "-genkeypair", "-keystore", str(new), "-storetype", "PKCS12",
                            "-alias", KEY_ALIAS, "-keyalg", "RSA", "-keysize", "2048", "-validity", "10000",
                            "-dname", "CN=ITF Collection", "-storepass", KEY_PASS, "-keypass", KEY_PASS,
                            "-noprompt"], env=dict(env), stdin=subprocess.DEVNULL, capture_output=True,
                           text=True, timeout=120)
        if r.returncode != 0 or not new.is_file():
            raise ToolError(f"Schlüssel nicht erzeugt: {(r.stderr or r.stdout).strip()[:200]}")
        os.rename(new, ks)
    except (OSError, subprocess.SubprocessError) as e:
        raise ToolError(f"Schlüssel nicht erzeugt: {e}") from e
    finally:
        _remove(new)
    return ks


def android_need_bytes(root: Path, game_ids: list[str]) -> int:
    """Platzbedarf des APK-Baus; ein vorhandener Build-Ordner baut nur noch inkrementell
    (gleiche Regel in launcher/src/setup_logic.cpp)."""
    need = APK_EXTRA_BYTES
    for g in game_ids:
        if not (root / "games" / g / "build-release-android-arm64").is_dir():
            need += ANDROID_BUILD_BYTES[g]
    return need


def default_jobs(meminfo: str, cpus: int) -> int:
    """Ein Compiler je 1,5 GB freiem Speicher, höchstens einer je Kern; 0 = unbekannt."""
    m = re.search(r"^MemAvailable:\s+(\d+) kB", meminfo, re.M)
    return max(1, min(cpus, int(m.group(1)) * 1024 // 1_500_000_000)) if m else 0


def build_apk(root: Path, jobs: int, emit: Callable[[dict], None], env: Mapping[str, str] = os.environ,
              skip_hash: bool = False, games: list[tuple[str, Path | None]] | None = None) -> int:
    """Baut die APK über build_all.py; ersetzt play/android/ITF-Collection.apk nur bei Erfolg."""
    usable = []
    for gid, disc in games or setup_games(root):
        if disc is None:
            emit({"event": "skip", "id": gid, "reason": "Disc fehlt"})
        else:
            usable.append((gid, disc))
    if not usable:
        raise ToolError("keine Disc gefunden: erst ein Spiel am PC einrichten")
    need = android_need_bytes(root, [g for g, _ in usable])
    free = shutil.disk_usage(root).free
    if free < need:
        raise ToolError(f"Zu wenig Platz: {mb(need)} nötig, {mb(free)} frei")
    sdk, _ = sdk_dir(root, env)
    ks = ensure_keystore(root, env)
    build_all = env.get("ITF_ANDROID_BUILD_ALL_OVERRIDE") or str(root / "tools" / "build_all.py")
    cmd = [sys.executable, build_all, "--platform", "android", "--android-abi", "arm64-v8a",
           "--json-progress", "--stop-on-stdin-eof"]
    if not jobs:
        try:
            jobs = default_jobs(Path("/proc/meminfo").read_text(encoding="ascii"), os.cpu_count() or 1)
        except OSError:
            pass
    if jobs:
        cmd += ["--jobs", str(jobs)]
    if skip_hash:
        cmd.append("--skip-hash-check")
    for gid, disc in usable:
        cmd += [f"--{gid}", str(disc)]
    child_env = dict(env, ANDROID_HOME=str(sdk), ANDROID_NDK_HOME=str(sdk / ANDROID_PACKAGES["ndk"].target),
                     ITF_ANDROID_KEYSTORE=str(ks), ITF_ANDROID_KEY_ALIAS=KEY_ALIAS, ITF_ANDROID_KS_PASS=KEY_PASS)
    sdl = sdl3_dir(root, env)
    if sdl is not None:
        child_env["PSX_SDL3_SOURCE_DIR"] = str(sdl)
    try:
        proc = subprocess.Popen(cmd, cwd=str(root), env=child_env, stdout=subprocess.PIPE, text=True,
                                encoding="utf-8", errors="replace")
    except OSError as e:
        raise ToolError(f"build_all.py nicht startbar: {e}") from e
    assert proc.stdout is not None
    for line in proc.stdout:
        line = line.rstrip("\n")
        try:
            obj = json.loads(line)
        except ValueError:
            obj = None
        if not isinstance(obj, dict):
            emit({"event": "log", "text": line})
        elif obj.get("event") != "result":
            emit(obj)
    code = proc.wait()
    if code != 0:
        return code
    src = root / "android" / "build" / "ITF-Collection.apk"
    dest = root / "play" / "android" / "ITF-Collection.apk"
    new = dest.with_name(dest.name + ".new")
    try:
        shutil.copyfile(src, new)
        os.replace(new, dest)
    except OSError as e:
        _remove(new)
        raise ToolError(f"APK nicht kopierbar: {e}") from e
    emit({"event": "apk", "path": str(dest)})
    return 0


# ---- USB (adb) ----------------------------------------------------------------

NO_DEVICE = "Kein Handy gefunden. USB-Debugging einschalten und per Kabel verbinden."
STATE_HINTS = {
    "device": "",
    "unauthorized": "Am Handy die USB-Debugging-Anfrage bestätigen.",
    "offline": "Handy neu verbinden.",
    "no permissions": ("Kein Zugriff auf das USB-Gerät: udev-Regeln fehlen. Das Paket android-tools (bzw. "
                       "android-udev-rules) installieren, dann Handy neu verbinden."),
}


def adb_path(root: Path, env: Mapping[str, str]) -> str:
    adb = sdk_dir(root, env)[0] / "platform-tools" / "adb"
    if not adb.is_file():
        raise ToolError("adb fehlt (Android-Werkzeuge)")
    return str(adb)


def parse_devices(text: str) -> list[tuple[str, str]]:
    devices, listing = [], False
    for line in text.splitlines():
        if line.startswith("List of devices attached"):
            listing = True
            continue
        serial, _, rest = line.strip().partition("\t") if "\t" in line else line.strip().partition(" ")
        rest = rest.strip()
        if listing and serial and rest:
            # „no permissions (udev …)“: Zustand ohne die Erklärung in Klammern.
            state = rest.split(" (")[0].split(";")[0].strip()
            devices.append((serial, state if state.startswith("no permissions") else state.split()[0]))
    return devices


def install_error(text: str) -> str:
    m = re.search(r"Failure \[([A-Z_]+)", text)
    code = m.group(1) if m else ""
    if code == "INSTALL_FAILED_UPDATE_INCOMPATIBLE":
        return ("Auf dem Handy ist eine ITF-App mit anderem Schlüssel. Erst dort deinstallieren (dabei gehen "
                "ihre Spielstände verloren), dann erneut versuchen.")
    if code == "INSTALL_FAILED_USER_RESTRICTED":
        return ("Das Gerät erlaubt keine Installation per USB. Bitte in den Ordner Download kopieren und dort "
                "antippen.")
    if code:
        return f"Installation fehlgeschlagen: {code}"
    last = [l for l in text.splitlines() if l.strip()]
    return "Installation fehlgeschlagen" + (f": {last[-1].strip()[:200]}" if last else "")


def _adb(args: list[str], root: Path, env: Mapping[str, str], timeout: int) -> subprocess.CompletedProcess:
    try:
        return subprocess.run([adb_path(root, env), *args], env=dict(env), stdin=subprocess.DEVNULL,
                              capture_output=True, text=True, encoding="utf-8", errors="replace", timeout=timeout)
    except subprocess.TimeoutExpired as e:
        raise ToolError("adb antwortet nicht (Handy neu verbinden)") from e
    except OSError as e:
        raise ToolError(f"adb nicht startbar: {e}") from e


def device_name(root: Path, serial: str, env: Mapping[str, str]) -> str:
    """Handelsname (Xiaomi), sonst Modell; leer, wenn das Gerät nicht antwortet."""
    for prop in ("ro.product.marketname", "ro.product.model"):
        try:
            name = _adb(["-s", serial, "shell", "getprop", prop], root, env, 10).stdout.strip()
        except ToolError:
            return ""
        if name:
            return name
    return ""


def list_devices(root: Path, env: Mapping[str, str], emit: Callable[[dict], None]) -> None:
    r = _adb(["devices"], root, env, 30)
    if r.returncode != 0:
        last = [l.strip() for l in (r.stderr + "\n" + r.stdout).splitlines() if l.strip()]
        raise ToolError("adb devices fehlgeschlagen" + (f": {last[-1][:200]}" if last else ""))
    devices = parse_devices(r.stdout)
    if not devices:
        emit({"event": "hint", "text": NO_DEVICE})
    for serial, state in devices:
        emit({"event": "device", "serial": serial, "state": state,
              "name": device_name(root, serial, env) if state == "device" else "",
              "hint": STATE_HINTS.get(state, f"Zustand {state}: Handy neu verbinden.")})


def built_apk(root: Path) -> Path:
    apk = root / "play" / "android" / "ITF-Collection.apk"
    if not apk.is_file():
        raise ToolError("APK fehlt (erst bauen)")
    return apk


DOWNLOAD = "/sdcard/Download/ITF-Collection.apk"


def push(root: Path, serial: str, env: Mapping[str, str]) -> None:
    """Für Geräte, die adb install sperren (Xiaomi): dort antippen."""
    apk = built_apk(root)
    r = _adb(["-s", serial, "push", str(apk), DOWNLOAD], root, env, 600)
    if r.returncode != 0:
        last = [l.strip() for l in (r.stdout + "\n" + r.stderr).splitlines() if l.strip()]
        raise ToolError("Kopieren fehlgeschlagen" + (f": {last[-1][:200]}" if last else ""))
    size = _adb(["-s", serial, "shell", "stat", "-c", "%s", DOWNLOAD], root, env, 30).stdout.strip()
    if size != str(apk.stat().st_size):
        raise ToolError("Kopie auf dem Gerät ist unvollständig, bitte erneut kopieren")


def install(root: Path, serial: str, env: Mapping[str, str]) -> None:
    apk = built_apk(root)
    r = _adb(["-s", serial, "install", "-r", str(apk)], root, env, 600)
    if r.returncode != 0 or "Success" not in r.stdout:
        raise ToolError(install_error(r.stdout + "\n" + r.stderr))


def main(argv: list[str], root: Path = ROOT, env: Mapping[str, str] | None = None,
         os_release: Path | None = None) -> int:
    if any(a in ("-h", "--help") for a in argv):
        print(__doc__)
        return 0
    env = os.environ if env is None else env
    out: TextIO = sys.stdout

    def emit(obj: dict) -> None:
        out.write(json.dumps(obj, ensure_ascii=False) + "\n")
        out.flush()

    result: dict = {"event": "result", "code": 0}
    try:
        if not argv:
            raise UsageError("Fehler: Befehl fehlt (check)")
        if argv[:2] == ["fetch", "android"] and len(argv) == 2:
            sdk, own = sdk_dir(root, env)
            if own and not sdk_complete(sdk) and not license_accepted(sdk):
                raise ToolError("Android-SDK-Lizenz nicht angenommen (erst license, dann accept-license)")
            if own:
                fetch_android(sdk, lambda pid, d, t: emit({"event": "progress", "id": pid, "done": d, "total": t}),
                              lambda: False, env=env)
        elif argv[:2] == ["fetch", "sdl3"] and len(argv) == 2:
            fetch_sdl3(root, lambda d, t: emit({"event": "progress", "id": "sdl3-source", "done": d, "total": t}),
                       env=env)
        elif argv and argv[0] == "build":
            rest, jobs, skip_hash = argv[1:], 0, False
            games: list[tuple[str, Path | None]] = []
            while rest:
                if rest[0] == "--skip-hash-check":
                    skip_hash, rest = True, rest[1:]
                elif rest[0] == "--jobs" and len(rest) > 1 and rest[1].isdigit():
                    jobs, rest = int(rest[1]), rest[2:]
                elif rest[0][2:] in GAMES and rest[0].startswith("--") and len(rest) > 1:
                    disc = Path(rest[1])
                    games.append((rest[0][2:], disc if disc.is_file() else None))
                    rest = rest[2:]
                else:
                    raise UsageError(f"Fehler: unbekannte Option: {rest[0]}")
            result["code"] = build_apk(root, jobs, emit, env=env, skip_hash=skip_hash, games=games)
        elif argv == ["devices"]:
            list_devices(root, env, emit)
        elif argv[:2] == ["push", "--serial"] and len(argv) == 3:
            push(root, argv[2], env)
        elif argv[:2] == ["install", "--serial"] and len(argv) == 3:
            install(root, argv[2], env)
        elif argv == ["license"]:
            text = license_text(env)
            emit({"event": "license", "id": LICENSE_ID, "text": text, "sha1": license_sha1(text)})
        elif argv[:2] == ["accept-license", "--sha1"] and len(argv) == 3:
            text = license_text(env)
            if license_sha1(text) != argv[2].lower():
                raise ToolError("Lizenztext hat sich geändert, bitte neu anzeigen und annehmen")
            accept_license(own_sdk(root), text)  # ein System-SDK hat eigene Vermerke
        elif argv[0] == "check" and len(argv) == 1:
            missing = check(root, env, os_release=os_release)
            sdk, own = sdk_dir(root, env)
            emit({"event": "sdk", "path": str(sdk), "own": own})
            for m in missing:
                emit({"event": "missing", **asdict(m)})
            result["missing"] = len(missing)
            result["code"] = 1 if missing else 0
        else:
            raise UsageError(f"Fehler: unbekannter Aufruf: {' '.join(argv)}")
    except UsageError as e:
        print(e, file=sys.stderr)
        result = {"event": "result", "code": 2}
        emit({"event": "error", "message": str(e), "code": 2})
    except ToolError as e:
        result = {"event": "result", "code": 1}
        emit({"event": "error", "message": str(e), "code": 1})
    except (Exception, KeyboardInterrupt) as e:  # noqa: BLE001 – der Assistent braucht ein result
        msg = "Fehler: abgebrochen" if isinstance(e, KeyboardInterrupt) else f"Fehler: unerwartet: {e!r}"
        result = {"event": "result", "code": 1}
        emit({"event": "error", "message": msg, "code": 1})
    emit(result)
    return result["code"]


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
