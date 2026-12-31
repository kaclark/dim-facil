// Standalone Typst source. For HTML, enable Typst's experimental html feature.
// Both outputs share all ten chapters. HTML assets are served by Dim.
#set document(title: "Behind Dim • From an open film to a local cinema", author: "Dim project")
#let green = rgb("#006c4a")
#let ink = rgb("#101b24")
#let online = () => "target" in std and target() == "html"
#let chapters = (
  ("origins", "Where the movies came from"),
  ("charge", "How Blender Studio made Charge"),
  ("collection", "Nine other ways to use Blender"),
  ("assets", "From a project page to a movie card"),
  ("port", "What the C port keeps from Dim"),
  ("scanner", "How a local video enters the library"),
  ("browser", "The WebAssembly interface"),
  ("playback", "Playback, seeking and conversion"),
  ("launch", "Making the launch film"),
  ("verify", "Build, verification and recovery"),
)
#let two(n) = if n < 10 { "0" + str(n) } else { str(n) }
#let scene-names = ("Intro", "Home", "Search", "My List", "Resume", "Open Dim")
#let chapter(n, body) = context {
  let (slug, name) = chapters.at(n - 1)
  if online() {
    html.elem("section", attrs: (id:slug), [
      #html.elem("span",attrs:(class:"number"),[Chapter #two(n)])
      #html.elem("h2", [#name])
      #body
    ])
  } else {
    pagebreak()
    text(10pt, weight:"bold", tracking:1.8pt, fill:green)[CHAPTER #two(n)]
    v(6pt)
    block(above:0pt, below:16pt)[#text(25pt,weight:"bold",fill:ink)[#name]]
    body
  }
}
#let sub(body) = context {
  if online() { html.elem("h3", body) }
  else {block(above:13pt,below:4pt)[#text(13pt,weight:"bold",fill:green,body)]}
}
#let film(slug,name) = link("https://studio.blender.org/projects/"+slug+"/",name)
#show: body => context {
  if online() {
    html.elem("html", attrs:(lang:"en"), [
      #html.elem("head",[
        #html.elem("meta",attrs:(charset:"utf-8"))
        #html.elem("meta",attrs:(name:"viewport",content:"width=device-width, initial-scale=1"))
        #html.elem("title",[Behind Dim • The launch film and production report])
        #html.elem("link",attrs:(rel:"stylesheet",href:"/report.css"))
        #html.elem("link",attrs:(rel:"icon",href:"/icon-192.png"))
        #html.elem("script",attrs:(defer:"",src:"/report.js"),[])
      ])
      #html.elem("body",[
        #html.elem("header",[
          #html.elem("a",attrs:(href:"/",class:"brand"),[dim])
          #html.elem("a",attrs:(href:"/"),[← Back to library])
          #html.elem("progress",attrs:(max:"1000",value:"0","aria-label":"Reading progress"),[])
        ])
        #html.elem("main",[
          #html.elem("div",attrs:(class:"intro"),[
            #html.elem("div",attrs:(class:"lead"),[
              #html.elem("span",attrs:(class:"number"),[Production report])
              #html.elem("h1",[Behind Dim])
              #html.elem("p",[How ten Blender open films became a working movie library on a flash drive.])
              #html.elem("div",attrs:(class:"files"),[
                #html.elem("a",attrs:(href:"/report.pdf"),[Read PDF ↗])
                #html.elem("a",attrs:(href:"/report.typ",download:"report.typ"),[Typst source ↓])
              ])
              #html.elem("a",attrs:(href:"/films.csv",download:"films.csv"),[Media inventory ↓])
            ])
            #html.elem("figure",[
              #html.elem("video",attrs:(controls:"",preload:"metadata",playsinline:"",poster:"/launch.jpg",src:"/launch.mp4","aria-label":"Dim launch film"),[
                #html.elem("track",attrs:(src:"/launch.vtt",kind:"captions",srclang:"en",label:"English"))
                #html.elem("a",attrs:(href:"/launch.mp4"),[Download the launch film])
              ])
              #html.elem("figcaption",[
                #html.elem("strong",[Launch film · 00:30])
                #html.elem("a",attrs:(href:"/launch.mp4",download:"dim-launch.mp4"),[Download MP4 ↓])
              ])
              #html.elem("div",attrs:(class:"cues",hidden:""),[
                #for name in scene-names { html.elem("button",attrs:(type:"button"),[#name]) }
              ])
            ])
          ])
          #html.elem("div",attrs:(class:"reading"),[
            #html.elem("aside",[
              #html.elem("span",attrs:(class:"number"),[Contents])
              #for (n,item) in chapters.enumerate() {
                html.elem("a",attrs:(href:"#"+item.at(0)),[
                  #html.elem("span", [#two(n+1)])#item.at(1)
                ])
              }
            ])
            #html.elem("article",body)
          ])
        ])
        #html.elem("footer",[
          #html.elem("a",attrs:(href:"/credits.html"),[Film and artwork credits])
          #html.elem("a",attrs:(href:"/source.tar.gz",download:""),[Application source ↓])
          #html.elem("a",attrs:(href:"/"),[Return to Dim →])
        ])
      ])
    ])
  } else {
    set page(paper:"a4", margin:(x:22mm,y:21mm),
      header: context if counter(page).get().first()>1 {
        text(9pt,fill:green,weight:"bold")[dim   /   PRODUCTION REPORT #h(1fr) FILM AND SOFTWARE]
      },
      footer: context if counter(page).get().first()>1 {
        line(length:100%,stroke:0.5pt+rgb("#bdcdc7"))
        text(9pt,fill:green)[Behind Dim #h(1fr) #counter(page).display("01") / 11]
      })
    set text(font:"DejaVu Sans",size:10pt,fill:ink,lang:"en")
    set par(leading:.56em, spacing:.85em)
    show link: set text(fill:green)
    show raw: set text(font:"DejaVu Sans Mono",size:8.6pt)
    show raw.where(block:true): it => block(width:100%,fill:rgb("#eef6f3"),inset:10pt,radius:5pt,it)
    page(fill:ink,[
      #set text(fill:white)
      #text(size:30pt,weight:"bold",fill:rgb("#1ce783"),tracking:-1.5pt)[dim]
      #v(25mm)
      #text(size:11pt,tracking:2pt,weight:"bold",fill:rgb("#1ce783"))[PRODUCTION REPORT]
      #v(2mm)
      #text(size:48pt,weight:"bold",tracking:-2pt)[Behind Dim]
      #v(4mm)
      #text(size:16pt)[How ten Blender open films became a working movie library on a flash drive.]
      #v(13mm)
      #line(length:100%,stroke:.7pt+rgb("#465562"))
      #v(4mm)
      #for (n,item) in chapters.enumerate() {
        block(width:100%,above:0pt,below:9pt)[
          #text(fill:rgb("#1ce783"),weight:"bold")[#two(n+1)] #h(8pt) #item.at(1)
          #h(1fr) #text(fill:rgb("#aabacf"))[#two(n+2)]
        ]
      }
      #v(1fr)
      #text(size:9pt,fill:rgb("#c2d5d6"))[LOCAL EDITION   /   C · FACIL.IO · WEBASSEMBLY · TYPST]
    ])
    body
  }
}

#chapter(1)[
  *Charge* is a 2022 animated short from Blender Studio. It appeared on the first home screen because the media folder was empty and I chose it as the lead film in a demonstration library. The film itself was already complete. Its creators made the character, factory, camera moves, lighting, soundtrack and final edit.

  #sub[Who made what]
  The #link("https://studio.blender.org/films/")[Blender open movie teams] made the ten films. Wikimedia Commons supplied smaller playback versions. Blender Studio supplied the header art and title graphics. The credits in the videos identify the artists and production teams.

  I built the C application, selected a collection, wrote short catalog descriptions, prepared the web graphics and integrated playback. I also produced a separate 30-second launch film using captures of the running app. I never opened Blender, ran a Blender Python script, downloaded production scenes, or rendered the ten shorts. The launch film uses interface captures and original motion graphics.

  #sub[Why ten films appeared]
  A working movie can reveal problems that a poster cannot. A long seek tests byte ranges. Moving between differently shaped pictures tests how the browser crops art. A partially watched film tests whether progress survives a restart. I added the sample films without asking first, which made the initial screen look like a populated personal library.

  The first implementation hid the examples as soon as a local movie appeared. When the owner asked to keep both collections, I changed the database query. It now lists personal files first and the open films afterwards. The Library panel counts each group separately. A switch can hide the entire example collection without deleting any file.

  #sub[What is actually stored]
  The ten WebM files occupy 401,025,225 bytes, about 382.45 MiB. They run for about 66 minutes and 9 seconds in total. Their 20 web graphics occupy 1,063,170 bytes. The app reads these from local storage during playback. Opening a title sends no viewing request to Wikimedia or Blender Studio.

  The public #link("https://github.com/kaclark/dim-facil/blob/main/web/films.csv")[media inventory] lists each file, its dimensions, byte count, SHA-256 checksum and provenance. Personal media and the watch database stay outside that inventory.
]

#chapter(2)[
  #film("charge","Charge") follows Einar into a battery factory where a security machine blocks his escape. It makes a useful case study because the same factory appears in two very different places, inside a three-dimensional film set and on a flat browser page.

  #sub[Planning the action]
  The Studio's #link("https://studio.blender.org/projects/charge/production-log/189/")[April production log] describes a problem with an early factory layout. The protagonist had too many escape routes. The artists revised the floor, added pits, built out the entrance area and darkened the surroundings so the action read clearly. Animators tried the sequence in a rough 3D version before finishing the shots. That preview stage is called previsualization.

  #sub[Making Einar move]
  The character team created a surface model, materials and a rig. The rig gives animators controls for pose and expression. The #link("https://studio.blender.org/characters/einar/v1/")[published Einar rig] is a separate Blender asset. It has its own version requirements and credit instructions. No copy of that rig is required to watch the movie here.

  #link("https://studio.blender.org/projects/charge/production-logs/2022/jul/")[July production notes] describe facial texture painting, work on hair shading, changes to character rigs and procedural placement of objects around Einar's home. Later #link("https://studio.blender.org/projects/charge/production-logs/?page=3")[production logs] discuss procedural wrinkles, fire and explosion effects, lighting and surface detail. These are examples of work by the Studio artists.

  #sub[Turning a set into a finished image]
  The team adjusted surface appearance, camera composition and lighting. Blender Studio's #link("https://studio.blender.org/blog/charge-premiere/")[release account] identifies EEVEE as the renderer. Rendering determines the pixels in each shot. The finished video already contains those pixels, along with its edit and audio.

  #sub[What Dim received]
  The copy on the drive is an 854 × 358 VP9 video with Opus audio. It runs 262.734 seconds and occupies 18,218,338 bytes. The banner uses a separate 1920 × 850 WebP backdrop and a transparent 1000 × 258 wordmark. That higher-resolution artwork explains why the home page can look sharper than the playing video. Dim places the title on the left and preserves the factory silhouette on the right.
]

#chapter(3)[
  Each project tested a different artistic or technical idea. The dimensions and times below describe the local files. The linked project pages describe the original productions.

  #sub[Animation and drawing]
  *#film("big-buck-bunny","Big Buck Bunny") · 2008 · 854 × 480 · 10m 35s.* The stylized characters and bright exterior scenes give this early open movie a very different silhouette from Charge. Its wide title graphic needs room above the lower edge of a card.

  *#film("hero","Hero") · 2018 · 854 × 358 · 3m 57s.* Daniel Martínez Lara's team explored Grease Pencil, which lets artists draw and animate strokes in Blender's 3D environment. The player receives the finished moving images.

  *#film("glass-half","Glass Half") · 2015 · 854 × 480 · 3m 13s.* The filmmakers explored a graphic cartoon look through viewport rendering. Their simplified shapes remain legible in a small card.

  #sub[Using 3D to control the look of 2D]
  *#film("coffee-run","Coffee Run") · 2020 · 854 × 358 · 3m 05s.* A sequence of relationship memories uses stylized rendering. The Studio later described how material choices softened the dimensional appearance of the objects.

  *#film("wing-it","Wing It!") · 2023 · 854 × 480 · 3m 58s.* The team's #link("https://studio.blender.org/blog/shading-and-rendering-of-wing-it/")[shading breakdown] explains how it manipulated lighting in EEVEE and anchored texture to moving objects. It also describes the connection to Coffee Run.

  *#film("sprite-fright","Sprite Fright") · 2021 · 854 × 358 · 10m 30s.* The artists exaggerated silhouettes and treated props like miniature models. Their #link("https://studio.blender.org/blog/sprite-fright-the-illusion-of-simplicity/")[design notes] explain how rigging gave animators control over the movement of hair.

  #sub[Environments, compositing and color]
  *#film("spring","Spring") · 2019 · 854 × 358 · 7m 44s.* A shepherd and dog meet enormous spirits. The #link("https://www.blender.org/press/spring-open-movie/")[release notes] describe using Blender 2.80 during development.

  *#film("tears-of-steel","Tears of Steel") · 2012 · 854 × 382 · 12m 14s.* Live-action photography, camera tracking and computer-generated effects share the frame. The #link("https://mango.blender.org/about/")[project account] explains the production and credits.

  *#film("singularity","Singularity") · 2026 · 854 × 358 · 6m 31s.* The #link("https://studio.blender.org/blog/singularity-premiere/")[premiere announcement] describes a painterly space adventure released in 4K HDR. The drive holds a smaller WebM rendition.
]

#chapter(4)[
  #sub[Choosing the files]
  I located the films in the #link("https://commons.wikimedia.org/wiki/Category:Blender_movies")[Wikimedia Commons collection], read each file page and selected its 480p VP9 WebM transcode. The 480p label describes a rendition class. The actual height varies with the aspect ratio. I copied those encodes to the drive unchanged and kept their credit sequences.

  The selection used temporary Python and HTTP tooling. I checked stream properties with FFprobe. The optional restoration script now uses a manifest of exact URLs and expected hashes, so a later download can be checked against the installed file. A changed upstream transcode needs review before replacing the recorded hash.

  #sub[Separating art from playback]
  The Blender Studio project pages contained a background image and a separate film logo. I downloaded those assets, compared them in a contact sheet, and encoded WebP copies with ImageMagick. For a pair of downloaded images, the following commands reproduce the conversion settings.

  ```sh
  convert header.png -quality 89 charge.webp
  convert logo.png -resize '1000x400>' -quality 94 charge-logo.webp
  ```

  The second command limits width and height while preserving proportions and avoiding enlargement. The source image can contain transparent padding. CSS adjusts each logo's visual size and uses a gradient to keep the title readable against the backdrop. The browser can load the art without opening the video stream.

  #sub[Attribution and provenance]
  The Commons records for #link("https://commons.wikimedia.org/wiki/File:Big_Buck_Bunny_4K.webm")[Big Buck Bunny] and #link("https://commons.wikimedia.org/wiki/File:Tears_of_Steel_in_4k_-_Official_Blender_Foundation_release.webm")[Tears of Steel] identify #link("https://creativecommons.org/licenses/by/3.0/")[CC BY 3.0]. The other eight film records identify #link("https://creativecommons.org/licenses/by/4.0/")[CC BY 4.0]. The app's Film credits page links each project, film page and license.

  Artwork remains credited to Blender Foundation and the artists. The #link("https://studio.blender.org/remixing/")[Studio's reuse guidance] says individual asset notices matter. The inventory links the Studio pages and the image URLs located there. Check the asset-specific notice before a new use. The application license covers the software separately.

  The public inventory records local output hashes. It does not independently authenticate authorship or promise that a remote host will keep serving identical bytes.
]

#chapter(5)[
  #sub[Reviewing the upstream design]
  I reviewed #link("https://github.com/Dusk-Labs/dim/tree/d9a4bd0b7e985398ee4f494bf6da8884ab84b8ef")[Dusk-Labs/Dim at revision d9a4bd0]. The Rust backend separates scanning, media matching, user progress, dashboard routes and streaming. The frontend requests a featured banner and rows of cards. The port keeps the interaction between those pieces and lets several viewers share one mounted collection.

  *Scanning.* The reference scanner in `dim-core/src/scanner/` uses FFprobe and filename metadata. The port's `src/library.c` walks the mounted tree, identifies episodes and stores file records in SQLite. Metadata can come from a local JSON file alongside a video.

  *Dashboard.* The reference routes in `dim-web/src/routes/dashboard.rs` assemble featured titles and rows such as recently added and continue watching. Dim on the drive serves a compact catalog. C compiled to WebAssembly determines which entries appear in each view. The initial screen favors local titles, and a separate list keeps track of saved items.

  *Progress.* The original database code in `dim-database/src/progress.rs` stores time against a user and media record. This version keeps separate saved lists, positions and timestamps for each viewer. Returning to a title on the same server restores its last position.

  *Transport.* The reference stream routes coordinate manifests and chunks. This implementation supports direct file delivery and HTTP byte ranges, plus on-demand MP4 and adaptive DASH encoding. Chapter 8 explains how the player switches quality and audio.

  #sub[Who can watch]
  A one-time code on the drive authorizes the first administrator, who inherits the old shared watch history. The administrator creates viewer accounts. Compose enables guest access after setup. Anyone with access to the site can browse and play the full library. Sign-in adds private lists and playback positions. The server verifies passwords with libsodium. Disabling an account revokes its sessions. The port has its own schema and protocol.

  #sub[Dependencies and licenses]
  The server compiles against the #link("https://github.com/facil-io/cstl/tree/983fbecaf4ec3397c945e0125068478be4415ed4")[facil.io C STL header at 983fbec] under MIT. The application source ships under AGPLv3. DM Sans has its own SIL Open Font License. The Source code link serves an archive generated at build time.
]

#chapter(6)[
  #sub[Starting with a copy]
  A real import began by checking that the source was a regular file, the destination had room and there was no conflicting filename. I copied the MP4 to a hidden temporary file in the data directory. I flushed the write, compared the two files byte by byte and renamed the verified copy. A separate JSON file supplied the display capitalization. The original stayed on its source drive.

  #sub[What the scanner sees]
  Compose exposes the host's data directory at `/library` and optional examples at `/samples`. Both mounts are read-only. A third directory, `/state`, holds the database and derived images and captions. Linux inotify watches directories for writes, moves and deletions. A background scan combines bursts of changes, and periodic checks catch missed events. It skips hidden entries and symbolic links and descends up to 40 levels. Linux openat2 constrains file opens to the selected root.

  A filename like `Field Notes (2019).mp4` supplies a title and year. `Field Notes S01E03.mkv` supplies a season and episode. Matching JSON can supply title, year, genre and description. A same-name JPEG takes precedence over an extracted frame. An example sidecar looks like this.

  ```json
  {"title":"Field Notes","genre":"Documentary","year":2019}
  ```

  #sub[Measuring the file and picking a still]
  FFprobe reads video height and duration. The scanner remembers size and modification time, so unchanged files generally avoid a repeat probe. For a new local file it seeks to one quarter of the rounded duration, extracts a single frame and limits its width to 1280 pixels. The cached image is a JPEG. A dark frame or a scene cut can be a poor cover, so the owner can add a hand-picked JPEG.

  A WebVTT file is served as a caption track. If only an SRT file exists, FFmpeg writes a WebVTT copy under the state directory. Movies and captions use file IDs in browser URLs.

  #sub[Matching a title]
  An administrator can send a search title to Cinemeta, review the results and select a match. SQLite stores the returned fields separately so removing a match restores local metadata. Automatic searches require an explicit opt-in. Only files present on the mounts appear in the library.

  #sub[What survives a scan]
  The combination of library type and relative path identifies an entry. An upsert refreshes metadata while retaining its saved flag and progress. The scanner records the paths it sees and hides missing ones after a successful pass. A rename can create a fresh history entry. Reusing a path for a different movie can carry over the previous position.
]

#chapter(7)[
  #sub[Which code runs where]
  The native executable handles HTTP requests, filesystem access, the SQLite database and FFmpeg subprocesses. The browser loads `app.wasm` from the same server. Clang compiles `src/app.c` for a freestanding wasm32 target with no C standard library or JavaScript framework.

  The server sends one tab-separated row per title. Its fields are ID, title, year, genre, description, season, episode, caption status, duration, height, art key, saved flag, playback position, last watch time, modification time and optional external ID. The browser binding copies the bytes into WebAssembly memory. C splits the fields, builds an index of matching entries and escapes text before inserting it into markup.

  #sub[How a click becomes a screen]
  The interface uses action numbers and item indices on buttons. The browser forwards a click to the exported C action handler. C chooses a page, applies the relevant filter and constructs markup. The browser host writes that markup into the page. The same model powers search, episode selection, featured titles and My List.

  The horizontal rails display up to 20 cards. A grid initially displays 60 entries, with Show More expanding the view. The catalog currently stops at 10,000 entries. Search uses ASCII case folding, so some non-English case pairs require exact spelling. Position changes reorder Continue Watching by recency.

  #sub[Why a small JavaScript host remains]
  The WebAssembly module calls imported functions in `web/bridge.js` for DOM updates, network requests, storage coordination, focus and browser media controls. Service-worker events live in `web/sw.js`. The application needs these browser interfaces even though the catalog and navigation logic are written in C.

  #sub[The visual design]
  The dark background and green primary action echo the requested streaming-service style. DM Sans, the Dim wordmark, outlines, title artwork and spacing establish the hierarchy. Large screens put text beside a landscape backdrop. On a phone, the picture moves above the controls. Media queries keep the main buttons within reach. The app honors reduced-motion preferences in its CSS.

  #sub[What offline means]
  The manifest defines standalone launch behavior and icons. The service worker caches the shell, report and public assets. It deletes the previous shared library cache on activation. Browsing the catalog, playing media and saving changes require the server. The browser checks for a new catalog revision every six seconds.
]

#chapter(8)[
  #sub[An ordinary play request]
  Play opens a native HTML video element and assigns a stream URL such as `/api/stream/11`. The server resolves the ID to a present database entry, opens it under the correct root and derives the MIME type. The number is an example. Each database assigns its own IDs.

  The browser may only need a section of the file. Asking for bytes 200 through 299 means exactly 100 bytes because both endpoints count. A successful request receives status 206 and a Content-Range header with the selected offsets and full length. The server passes the file descriptor, starting offset and byte count to facil.io.

  To inspect a range, open the network panel and seek within the movie. Select the stream request and compare its Range and Content-Range headers. Set `DIM_GUESTS=0` to restrict playback to signed-in viewers.

  The server accepts a single closed, open-ended or suffix range. It clamps an oversized end to the last byte and rejects unsatisfiable or multiple ranges with status 416. Seeking relies on the browser understanding the video's container index and codec. A successful HTTP response alone cannot prove a decoder works.

  #sub[When conversion helps]
  An MP4 filename describes a container. The streams inside might use AV1, H.264 or another codec. If native playback fails, Convert to MP4 asks FFmpeg for a compatibility copy. It selects the first video stream and optional first audio stream, encodes H.264 with 4:2:0 pixel format, and encodes stereo AAC. The width is limited to 1920 pixels.

  The server runs one conversion at a time with a four-hour timeout. It waits for a complete, seekable file before playback. Temporary output lives inside the container and can consume substantial host storage. Removing the container discards the copy. The original remains on the read-only mount.

  #sub[Adaptive video and alternate audio]
  Choosing Adaptive tells FFmpeg to produce two H.264 renditions with aligned four-second segments and a separate AAC stream for each audio track. The player can start as soon as segments appear. The WebAssembly selector uses recent download speed and buffered time to decide which rendition to request next. A browser binding reads the DASH manifest and appends segments through Media Source Extensions. Changing languages reopens the stream at the current position.

  A Compose override grants access to a Linux render device. The server performs a short VA-API encode at startup. It retries a failed hardware job with the software encoder. Direct playback avoids both encoding paths.

  #sub[Remembering a position]
  The C client checks media time updates and usually persists a change of at least ten seconds. Pause and close request a final update. At the end the position resets to zero, taking the film off Continue Watching. An unexpected power loss can discard the latest unsaved seconds.

  #sub[What was tested]
  I compared a range against source bytes, played a real AV1/AAC file in Chromium, jumped one hour into it and verified that playback advanced. A separate AVI fixture exercised the conversion path. Those checks cover the tested browser and codecs. Other devices may have different decoder support.
]

#chapter(9)[
  #sub[The brief and the capture library]
  The launch film needed to show what a viewer can do in half a minute. I started an isolated container with the open films, a separate SQLite store and an empty personal-media mount. Playwright opened the actual app in Chromium at desktop and phone viewport sizes. I captured the home screen, a featured-title change, search, details, My List and Continue Watching.

  I set example progress and saved flags in the isolated database to illustrate those features. The demonstration contains no personal movie footage or individual viewing history. It presents edited screen captures with camera moves and transitions. The timing of each shot was chosen for readability.

  #sub[The 30-second edit]
  *00–04 seconds.* A darkened array of interface images moves behind the green Dim wordmark. The opening line introduces the idea of a personal library on a drive.

  *04–10 seconds.* The view moves toward the Home screen and dissolves from Charge to Spring. This shows the same interface working with two distinctly different compositions.

  *10–16 seconds.* A search for sci-fi yields three cards. A separate shot shows the detail panel for Spring and the controls for playback and saving.

  *16–22 seconds.* Two phone captures pair the home screen with the saved collection. Both use the actual responsive layout.

  *22–26 seconds.* The camera moves across Continue Watching so the green progress bars are easy to compare. *26–30 seconds.* The wordmark, website address and film-art credit close the piece.

  #sub[Picture, music and captions]
  A temporary Node canvas script laid out the captures, typography and backgrounds on a 1920 × 1080 canvas. It evaluated entrance curves and fades at 24 frames per second and piped the resulting 720 RGBA frames into FFmpeg. The encoder used H.264, CRF 17, a 4:2:0 pixel format and front-loaded MP4 metadata.

  OpenAI Sound generated an original instrumental cue from a brief for a 120 BPM electronic pulse with plucked synths and a soft ending. The edit raised the level by 3 dB and faded the last 0.7 seconds. FFmpeg encoded AAC at a target of 192 kb/s. Both streams last 30 seconds. English WebVTT captions provide the written cues. The launch movie uses credited open-film imagery and its own score.
]

#chapter(10)[
  #sub[Building the app and this document]
  From the platform folder, the following commands rebuild both editions with Typst 0.14.2 and start Dim. The two report outputs are also committed, so running the server does not require a Typst installation. DejaVu Sans and DejaVu Sans Mono are used for the PDF.

  ```sh
  typst compile web/report.typ web/report.pdf
  typst compile --features html web/report.typ web/report.html
  docker compose up -d --build --wait
  curl -fsS http://localhost:9887/health
  python3 tests/smoke.py
  ```

  Typst's HTML export is experimental. The same ten chapter bodies feed the print and web layouts. The HTML version adds a native video, links and a table of contents. A second C module, `report.wasm`, maps segment buttons to seconds and computes the active scene, reading position and current chapter. A browser binding connects those values to the controls. The main text and video remain available if the module fails to load.

  #sub[What is backed up]
  The Git repository holds application source, configuration, tests, film credits, converted artwork, the inventory, report editions and the finished launch video. The ten full films are optional downloads. Run `python3 restore.py` to fetch missing copies and compare them with the recorded hashes. A changed or unavailable upstream file can prevent an exact restore. Keep a second copy if that matters.

  The repository excludes personal videos, local watch history and temporary production files. The rendered launch movie is preserved separately from the original editing environment. The downloadable application source archive also excludes private media and state.

  #sub[Checks and safe shutdown]
  The isolated smoke test generates fixtures, checks metadata and captions, compares ranges, restarts its container, verifies account isolation and persistence, and tests automatic scans, MP4 conversion and multi-track DASH output. Browser checks cover actual decoding, keyboard and pointer actions, layout, seeking and quality changes. Installability checks were run in Chromium.

  The host binds to loopback on port 9887 and forwards to port 8000 inside the container. Create the administrator using the code in `state/setup-code`. Remote access requires an HTTPS proxy to protect credentials in transit. FAT32 limits a single file to less than 4 GiB. Before ejecting the drive, run `docker compose down`, leave the mounted directory and use the operating system's eject command. Back up the media and state separately before any future filesystem change.
]
