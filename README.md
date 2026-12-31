# Dim for a removable drive

A self-hosted, multi-user C port of the media-library and playback experience in [Dusk-Labs/Dim](https://github.com/Dusk-Labs/dim/tree/d9a4bd0b7e985398ee4f494bf6da8884ab84b8ef). The server uses facil.io, SQLite and FFmpeg. Clang compiles the interface to WebAssembly. The green and charcoal interface uses original Dim branding.

![Dim’s desktop home screen with Charge featured above the Recently Added row](docs/desktop.jpg)

<p>
  <img src="docs/details.jpg" alt="Signed-in view of Spring with Resume and My List controls" width="74%">
  <img src="docs/mobile.jpg" alt="Mobile home page showing Spring and guest playback" width="22%">
</p>

These screenshots show a demo library of Blender open films. [Film and artwork credits](web/credits.html) © Blender Foundation.

## Who can watch

**Guest playback is on by default in Compose after administrator setup.** Anyone who can reach the server can browse, search and stream every indexed movie, including new files added to the watched folders. Guests can request compatibility and DASH encodes, which share the server’s single encoder and use temporary disk space. Set `DIM_GUESTS=0` in `.env` and run `docker compose up -d` to require sign-in for playback.

Choose **Sign in** for My List and Continue Watching. Dim skips progress updates for guests. Only administrators can manage accounts, run manual scans or change metadata matches.

## Start and stop

Run the following from the movies folder with Docker Engine and the Compose plugin running. The first build needs network access to Debian packages. Subsequent starts can use the image offline.

```sh
cd platform
docker compose up -d --build
docker compose ps
```

Open Dim on the loopback interface at port **9887**. On first launch, retrieve the one-time setup code locally.

```sh
docker compose exec dim cat /state/setup-code
```

Enter the code in the browser and choose an administrator username and password. The code changes on restart until used, then the server removes the file. The first account inherits the previous shared list and watch positions. Usernames accept 1–32 letters, digits, dots, underscores or dashes. Choose a password of at least 12 characters and at most 256 UTF-8 bytes.

Use the profile icon and **My account** to change your password. The administrator can also create viewers, disable or re-enable access, and reset viewer passwords. Everyone sees the same files. Each viewer has an independent My List and Continue Watching. Sign out before handing a shared browser to someone else.

Before ejecting, run these commands from the platform folder and use the operating system's eject action.

```sh
docker compose down
cd ~
```

The container does not restart automatically. On the same host use `docker compose up -d` from this folder to start again. SQLite history and artwork persist on the drive. DASH segments and compatibility encodes are lost when the container is removed.

## Add videos

1. Copy videos to `../data/`. Subfolders work. The container mounts the folder read-only.
2. Dim watches both mounts recursively with Linux inotify. After a file closes or moves, allow time for probing and the browser’s six-second refresh. The server also scans at startup and periodically. Administrators can use **Rescan Library** from the profile menu.
3. Select a card for details. Use **Play** or the episode picker. Press **/** for search. The player offers browser-native seeking, fullscreen, and captions when available. For signed-in viewers, closing playback saves the position. Completed videos leave Continue Watching.

A typical layout is shown below. Metadata, artwork and captions are optional and share the video's base filename.

```text
movies/
  data/
    Film Title (2019).mp4
    Film Title (2019).jpg
    Film Title (2019).json
    Film Title (2019).srt
    Series/
      Show Name S01E01.mkv
      Show Name S01E02.webm
      Show Name S01E02.vtt
  platform/
    compose.yml
    examples/
    state/
```

For a custom title, genre or description, use a UTF-8 JSON object like this one. For TV episodes use the same series title across episodes. WebVTT captions take precedence over UTF-8 SubRip. Without a JPG the scanner extracts a video frame.

```json
{"title":"Film Title","year":2019,"genre":"Adventure","description":"Two friends set off across the mountains."}
```

Your videos appear first, followed by up to ten Blender open films from `examples/` (about 383 MiB). Set `DIM_SAMPLES=0` in a `.env` file beside Compose and run `docker compose up -d` to disable them. The optional WebM files are mounted read-only and excluded from builds and source downloads. [Film and artwork credits](web/credits.html) are also available in the app.

FAT32 limits each file to less than 4 GiB. For a Linux-only drive, ext4 supports larger movies and Unix permissions. You can also point `DIM_MEDIA` at an absolute path on another filesystem. Use a distinct state directory for unrelated collections, since watch history is keyed by relative path.

## Moving to a new drive

1. From `platform/`, run `docker compose down`. Back up `../data/`, `state/`, `.env` and `examples/` to a separate disk. Keep this backup private. The database contains accounts, session records and watch history. Verify the copies before formatting anything.
2. Close terminals and apps using the drive. If reformatting, check the volume ID and hardware serial first. Formatting erases the selected partition.
3. On the mounted destination, create a writable `movies/` directory. From that directory, run `git clone git@github.com:kaclark/dim-facil.git platform`.
4. Restore the video files and sidecars into `movies/data/`. Restore the saved contents of `state/` and `examples/` and the original `.env` under `movies/platform/`. Confirm the configured container user can write to `state/`.
5. From `movies/platform/`, run `docker compose up -d --build --wait`. Verify the library and your existing login. If the app asks you to create an administrator again, check that the restored `state/dim.db` is mounted before continuing.

## Remote metadata

Open a personal title as administrator and choose **Find metadata**. Check the title before searching. Dim sends the query to Cinemeta over HTTPS and retrieves details by IMDb ID when you select a result. It stores the title, year, genres and description in SQLite. **Edit metadata match** lets you change or remove it and recover local values. Matches apply to the selected file, including individual episodes matched to a series. Search never adds a video.

Automatic matching is off by default. To opt in, set `DIM_AUTO_MATCH=1` in `.env` and run `docker compose up -d`. This shares personal library titles with Cinemeta after scans. Dim accepts a single exact title match, checking the year when known. It skips samples and manually cleared entries. No account, video bytes or directory path is sent to the provider.

## Quality, audio and hardware encoding

Direct play starts immediately for compatible files. On browsers with Media Source Extensions, choose **Adaptive**, **Low** or **High** in the player to start an on-demand DASH encode. The two H.264 renditions use four-second segments at 24 fps, up to 1080p. Adaptive playback starts low and uses measured throughput and buffer depth to choose subsequent segments in WebAssembly. Multiple audio streams produce a second menu. Selecting a track switches to DASH with that stream encoded as stereo AAC. Seeking ahead of the encoder has to wait for the requested segment.

For Linux hosts with a VA-API H.264 encoder, add these settings to `.env`. Replace `110` with the result of `stat -c %g /dev/dri/renderD128`.

```ini
COMPOSE_FILE=compose.yml:compose.vaapi.yml
DIM_RENDER_GID=110
```

Run `docker compose up -d` and check **My account** for the active encoder. Set `DIM_RENDER_DEVICE` for a different render node. On a host without that device, remove the override from `COMPOSE_FILE` before starting. The base configuration uses software encoding. With the override, Dim probes the device and retries in software if hardware encoding fails. Both DASH and MP4 use the same single job slot with a four-hour timeout. Allow space for both renditions and all audio tracks in Docker storage. Removing the container clears temporary output.

## Deployment and PWA

- The default host port is 9887, bound to the loopback interface. Set `DIM_PORT` to change it. Keep this binding. For remote access, use a trusted HTTPS reverse proxy that overwrites `X-Forwarded-Proto` with `https`. Set `DIM_SECURE_COOKIE=1` for HTTPS-only access. The server stores libsodium password hashes and hashed session tokens. Browser sessions expire in seven days. Password changes and disabling a user revoke existing sessions. Keep the drive and its backups private. FAT32 cannot enforce per-file Unix permissions.
- Linux with openat2 support (kernel 5.6 or later) is required in the Docker host or VM. The image runs as UID/GID 1000. Set `DIM_UID` and `DIM_GID` if the drive belongs to another account. The process needs write access to `state/`. When reconstructing from a source archive, create `state/`, `examples/` and `../data/` before starting Compose.
- Install from the browser's Install app or Add to Home Screen menu where supported. The worker caches public assets including the shell and report. The catalog, library artwork and streams stay out of the offline cache. The launch film, report, credits, sample artwork and source archive remain public.
- If direct decoding fails, **Convert to MP4** prepares a complete H.264/AAC compatibility copy using the first audio stream.
- The current UI reads up to 10,000 titles. Search matches titles, genres and years with ASCII case folding. Only use trusted media. Hidden entries, symlinks and directories deeper than 40 levels are skipped.

## Upstream review and implementation

Reviewed Dim at commit `d9a4bd0b7e985398ee4f494bf6da8884ab84b8ef`. The code below implements a subset of its behavior independently. It has a new schema and wire protocol. It cannot import an upstream database or serve an upstream client.

| Upstream code | Port |
| --- | --- |
| `dim-core/src/scanner/`, `dim-extern-api/src/filename.rs` | `src/library.c` walks one mounted tree, parses years and SxxExx markers, probes files and maintains SQLite metadata. It matches sidecars locally. |
| `dim-web/src/routes/dashboard.rs`, `ui/src/api/v1/dashboard.ts` | `src/app.c` constructs the featured carousel, Recently Added, Continue Watching, search, episode selection and watchlist from a single catalog. |
| `dim-database/src/progress.rs` | Per-user, per-file progress and timestamps persist in SQLite. Missing paths are hidden and history is kept for files that return. |
| `dim-web/src/routes/stream.rs` | `src/server.c` implements HTTP byte ranges, streams open file descriptors, serves subtitles, and exposes FFmpeg conversion status. |

The new server modules are `src/accounts.c`, `src/matching.c`, `src/watch.c` and `src/encode.c`. The browser checks the catalog revision over HTTP. C compiled to Wasm handles catalog navigation, filtering, playback progress and bitrate selection. Browser bindings in `web/bridge.js`, `web/accounts.js` and `web/media.js` handle DOM events, account forms, networking and Media Source playback. `web/sw.js` handles service-worker events. There is no Node runtime or front-end framework in the image.

## Build and verification

The Docker build compiles both binaries from source. The optional native build uses a C11 compiler, development headers for SQLite, libsodium and libcurl, Clang 15 and LLD 15. Run `make` on an executable filesystem. The flash drive's mount flags may prevent running a native binary directly. The Docker image runs it on the container filesystem.

After building, run `python3 tests/smoke.py` with Docker, Python 3 and FFmpeg on the host. It launches a temporary container with generated fixtures and an ephemeral loopback port. It checks guest playback, history isolation, account setup, migration, permissions, session revocation, scanning, subtitles, thumbnails, byte ranges, persistence, MP4 conversion, multi-audio DASH output, filesystem events and PWA assets. It leaves the live library untouched.

## Licensing

AGPLv3, see [LICENSE.md](LICENSE.md). The footer links to a build-time archive of the corresponding source. [facil.io C STL](https://github.com/facil-io/cstl/tree/983fbecaf4ec3397c945e0125068478be4415ed4) is vendored at commit `983fbecaf4ec3397c945e0125068478be4415ed4` under [MIT](vendor/LICENSE). DM Sans uses the [SIL Open Font License](web/FONT.txt). The films and artwork retain their own Creative Commons licenses.

## Behind Dim

Choose **Behind Dim** in the main navigation to watch the captioned 30-second launch film and read the production report. The browser edition supports chapter links, video segment selection and a reading indicator. The player uses native media controls.

The [Typst source](web/report.typ) builds [the PDF](web/report.pdf) and [the HTML article](web/report.html) with `make report` using Typst 0.14.2 with DejaVu Sans and DejaVu Sans Mono. HTML export is experimental. Both editions are checked in so the normal Docker build works without Typst. Run `docker compose up -d --build` after a report change. The build compiles `src/report.c` to WebAssembly for the video cues and reading indicator.

A fresh checkout contains the [film inventory](web/films.csv), artwork, and final launch video. To restore the ten optional Wikimedia transcodes run `python3 restore.py` from this folder, then rescan. The script verifies SHA-256 for new downloads and skips existing files. The inventory identifies the original film pages, artwork locations and licenses. The launch film uses captures of the open-film collection, artwork © Blender Foundation, an OpenAI Sound instrumental cue, and a separate demo watch history.

Personal videos, metadata in the sibling data folder, SQLite state, environment files and the optional WebM files are excluded from Git. Back up personal data and stopped application state separately.
