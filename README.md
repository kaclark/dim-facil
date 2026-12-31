# Dim for a removable drive

A local, single-viewer C port of the media-library and playback experience in [Dusk-Labs/Dim](https://github.com/Dusk-Labs/dim/tree/d9a4bd0b7e985398ee4f494bf6da8884ab84b8ef). The server uses facil.io, SQLite and FFmpeg. Clang compiles the interface to WebAssembly. The green and charcoal interface uses original Dim branding.

## Start and stop

Run the following from the movies folder with Docker Engine and the Compose plugin running. The first build needs network access to Debian packages. Subsequent starts can use the image offline.

```sh
cd platform
docker compose up -d --build
docker compose ps
```

Open Dim in your browser using the host port shown by `docker compose ps`. To stop before ejecting, run these commands from the platform folder and then use the operating system's eject action.

```sh
docker compose down
cd ~
```

The container does not restart automatically. On the same host use `docker compose up -d` from this folder to start again. SQLite history and artwork persist on the drive. Compatibility encodes are lost when the container is removed.

## Add videos

1. Copy videos to `../data/`. Subfolders work. The container mounts the folder read-only.
2. Click the green D in the header and choose **Rescan Library**. Dim also scans at startup.
3. Select a card for details. Use **Play**, **My List** or the episode picker. Press **/** for search. The player offers browser-native seeking, fullscreen, and captions when available. Closing playback saves the position. Completed videos leave Continue Watching.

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

This drive uses FAT32. Each individual file must be smaller than 4 GiB. For larger files, point `DIM_MEDIA` at an absolute path on a filesystem that supports them. Use a distinct state directory for unrelated collections, since watch history is keyed by relative path.

## Deployment and PWA

- The default host port is 9887, bound to the loopback interface. Set `DIM_PORT` to change it. There is one shared local profile and no authentication. Keep the loopback binding. Avoid exposing the server to untrusted networks.
- Linux with openat2 support (kernel 5.6 or later) is required in the Docker host or VM. The image runs as UID/GID 1000. Set `DIM_UID` and `DIM_GID` if the drive belongs to another account. The process needs write access to `state/`. When reconstructing from a source archive, create `state/`, `examples/` and `../data/` before starting Compose.
- Install from the browser's Install app or Add to Home Screen menu where supported. After a successful visit the service worker stores the shell, last complete catalog and viewed artwork in the browser. Clear site data to remove that local copy. Streaming, saving changes and rescanning require the server. No video files are saved in the browser's offline cache.
- A browser can play only its supported codecs directly. If decoding fails, **Convert to MP4** requests one software encode at a time using H.264/AAC. This can take a while and needs free space on the Docker host. Playback waits for the complete file. A conversion times out after four hours. Remove the container with `docker compose down` to reclaim this temporary storage.
- The current UI reads up to 10,000 titles. Search matches titles, genres and years with ASCII case folding. Only use trusted media. Hidden entries, symlinks and directories deeper than 40 levels are skipped.

## Upstream review and implementation

Reviewed Dim at commit `d9a4bd0b7e985398ee4f494bf6da8884ab84b8ef`. The code below implements a subset of its behavior independently. It has a new schema and wire protocol. It cannot import an upstream database or serve an upstream client.

| Upstream code | Port |
| --- | --- |
| `dim-core/src/scanner/`, `dim-extern-api/src/filename.rs` | `src/library.c` walks one mounted tree, parses years and SxxExx markers, probes files and maintains SQLite metadata. It matches sidecars locally. |
| `dim-web/src/routes/dashboard.rs`, `ui/src/api/v1/dashboard.ts` | `src/app.c` constructs the featured carousel, Recently Added, Continue Watching, search, episode selection and watchlist from a single catalog. |
| `dim-database/src/progress.rs` | Per-file progress and timestamps persist in SQLite. Missing paths are hidden and history is kept for files that return. |
| `dim-web/src/routes/stream.rs` | `src/server.c` implements HTTP byte ranges, streams open file descriptors, serves subtitles, and exposes FFmpeg conversion status. |

The port omits upstream user management, remote metadata matching, file watchers, WebSocket updates, multiple audio selection, hardware encoding and adaptive DASH streaming. The browser needs a small JavaScript host in `web/bridge.js` for DOM operations, events, networking, WebAssembly loading and HTML media APIs. `web/sw.js` implements browser service-worker events and caching. The application state, filtering, progress logic and markup generation are C compiled to Wasm. There is no Node runtime or front-end framework in the image.

## Build and verification

The Docker build compiles both binaries from source. The optional native build uses a C11 compiler, SQLite development headers, Clang 15 and LLD 15. Run `make` on an executable filesystem. The flash drive's mount flags may prevent running a native binary directly. The Docker image runs it on the container filesystem.

After building, run `python3 tests/smoke.py` with Docker, Python 3 and FFmpeg on the host. It launches a temporary container with generated fixtures and an ephemeral loopback port. It checks scanning, subtitles, thumbnails, byte ranges, persisted state, MP4 conversion, removal and PWA assets. It leaves the live library untouched.

## Licensing

AGPLv3, see [LICENSE.md](LICENSE.md). The footer links to a build-time archive of the corresponding source. [facil.io C STL](https://github.com/facil-io/cstl/tree/983fbecaf4ec3397c945e0125068478be4415ed4) is vendored at commit `983fbecaf4ec3397c945e0125068478be4415ed4` under [MIT](vendor/LICENSE). DM Sans uses the [SIL Open Font License](web/FONT.txt). The films and artwork retain their own Creative Commons licenses.

## Behind Dim

Choose **Behind Dim** in the main navigation to watch the captioned 30-second launch film and read the production report. The browser edition supports chapter links, video segment selection and a reading indicator. The player uses native media controls.

The [Typst source](web/report.typ) builds [the PDF](web/report.pdf) and [the HTML article](web/report.html) with `make report` using Typst 0.14.2 with DejaVu Sans and DejaVu Sans Mono. HTML export is experimental. Both editions are checked in so the normal Docker build works without Typst. Run `docker compose up -d --build` after a report change. The build compiles `src/report.c` to WebAssembly for the video cues and reading indicator.

A fresh checkout contains the [film inventory](web/films.csv), artwork, and final launch video. To restore the ten optional Wikimedia transcodes run `python3 restore.py` from this folder, then rescan. The script verifies SHA-256 for new downloads and skips existing files. The inventory identifies the original film pages, artwork locations and licenses. The launch film uses captures of the open-film collection, artwork © Blender Foundation, an OpenAI Sound instrumental cue, and a separate demo watch history.

Personal videos, metadata in the sibling data folder, SQLite state, environment files and the optional WebM files are excluded from Git. Back up personal data and stopped application state separately.
