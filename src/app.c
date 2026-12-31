// Freestanding C application. All domain state and markup live in Wasm.
// The imports are browser operations provided by web/bridge.js.
#define HOST(name) __attribute__((import_module("browser"), import_name(#name)))
#define EXPORT(name) __attribute__((export_name(#name)))
HOST(draw) void draw(int target, const char *html, int length);
HOST(navigate) void navigate(int page);
HOST(play) void play(int id, int start, int captions, const char *name);
HOST(close) void close_view(int player);
HOST(write) void write_value(int saved, int id, int value);
HOST(scroll) void scroll_row(int row, int direction);
HOST(refresh) void refresh(void);
HOST(convert) void convert(int id);
HOST(notify) void notify(const char *message);
HOST(install) void install(void);

#define MAX_ITEMS 10000
#define PAGE_SIZE 60
typedef struct {
    char *title, *year, *genre, *text, *art, *version, *external;
    int id, season, episode, captions, duration, height, saved, delta, watched;
} Movie;
static Movie items[MAX_ITEMS];
static char data[24 * 1024 * 1024], html[6 * 1024 * 1024], query[512];
static int admin, signed_in;
static int count, page, slide, used, detail = -1, playing = -1, limit = PAGE_SIZE, scan_state;
static int nitems, indices[MAX_ITEMS], features[5], nfeatures;
static const char *pages[] = {"Home",
                              "Movies",
                              "TV Shows",
                              "My List",
                              "Search",
                              "Recently Added",
                              "Continue Watching",
                              "Under 5 Minutes",
                              "Sci-Fi & Fantasy",
                              "All Titles"};
enum Page { HOME, MOVIES, SHOWS, SAVED, SEARCH, RECENT, CONTINUE, SHORTS, FANTASY, ALL };
enum Action {
    DETAIL = 5,
    PLAY,
    SAVE,
    PREV,
    NEXT,
    SLIDE,
    LEFT,
    RIGHT,
    CLOSE,
    STOP,
    SETTINGS,
    SCAN,
    VIEW,
    MORE,
    RESTART,
    CONVERT,
    INSTALL
};

static int number(const char *s) {
    unsigned n = 0;
    while (*s >= '0' && *s <= '9')
        n = n * 10 + *s++ - '0';
    return (int)n;
}
static int lower(int c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }
static int contains(const char *s, const char *word) {
    if (!*word) return 1;
    for (; *s; s++) {
        int n = 0;
        while (word[n] && lower(word[n]) == lower(s[n]))
            n++;
        if (!word[n]) return 1;
    }
    return 0;
}
static int same(const char *a, const char *b) {
    while (*a && *a == *b) {
        a++;
        b++;
    }
    return *a == *b;
}
static void put(char c) {
    if (used < (int)sizeof html) html[used++] = c;
}
static void raw(const char *s) {
    while (*s)
        put(*s++);
}
static void num(unsigned n) {
    if (n >= 10) num(n / 10);
    put('0' + n % 10);
}
static void escaped(const char *s) {
    for (; *s; s++)
        switch (*s) {
        case '<':
            raw("&lt;");
            break;
        case '>':
            raw("&gt;");
            break;
        case '&':
            raw("&amp;");
            break;
        case '"':
            raw("&quot;");
            break;
        case 39:
            raw("&#39;");
            break;
        default:
            put(*s);
        }
}
static void flush(int target) {
    draw(target, html, used);
    used = 0;
}
static void icon(const char *symbol) {
    raw("<svg aria-hidden=true><use href=#");
    raw(symbol);
    raw("></use></svg>");
}
static void button(int action, int i, const char *css, const char *label) {
    raw("<button data-a=");
    num(action);
    raw(" data-i=");
    num(i);
    raw(" class=\"");
    raw(css);
    put('"');
    if (label) {
        raw(" aria-label=\"");
        escaped(label);
        put('"');
    }
    put('>');
}
static void control(int a, int i, const char *css, const char *label, const char *symbol) {
    button(a, i, css, label);
    icon(symbol);
    raw("</button>");
}
static void art(Movie *m, int lazy) {
    raw("<img class=backdrop alt=\"\" ");
    if (lazy) raw("loading=lazy ");
    raw("src=\"");
    if (*m->art) {
        raw("/art/");
        escaped(m->art);
        raw(".webp");
    } else {
        raw("/api/art/");
        num(m->id);
        raw("?v=");
        escaped(m->version);
    }
    raw("\">");
}
static void title(Movie *m) {
    if (*m->art) {
        raw("<img class=\"logo ");
        escaped(m->art);
        raw("\" src=\"/art/");
        escaped(m->art);
        raw("-logo.webp\" alt=\"");
        escaped(m->title);
        raw("\">");
    } else {
        escaped(m->title);
    }
}
static void episode(Movie *m) {
    raw("S");
    if (m->season < 10) put('0');
    num(m->season);
    raw(" E");
    if (m->episode < 10) put('0');
    num(m->episode);
}
static void time_label(int seconds) {
    if (seconds < 60) {
        num(seconds);
        raw("s");
        return;
    }
    int minutes = (seconds + 30) / 60;
    if (minutes >= 60) {
        num(minutes / 60);
        raw("h ");
    }
    if (minutes % 60 || !minutes) {
        num(minutes ? minutes % 60 : 1);
        raw("m");
    }
}
static void meta(Movie *m) {
    raw("<div class=meta>");
    if (*m->year) {
        raw("<span>");
        escaped(m->year);
        raw("</span>");
    }
    if (m->episode) {
        raw("<span>");
        episode(m);
        raw("</span>");
    }
    if (m->duration) {
        raw("<span>");
        time_label(m->duration);
        raw("</span>");
    }
    raw("<span>");
    escaped(m->genre);
    raw("</span>");
    if (m->height >= 720) raw(m->height >= 2160 ? "<b>4K</b>" : "<b>HD</b>");
    if (m->captions) raw("<b>CC</b>");
    raw("</div>");
}
static void actions(int i, int panel) {
    Movie *m = items + i;
    raw("<div class=actions>");
    button(PLAY, i, "play", 0);
    icon("play");
    raw(m->delta ? "Resume" : "Play");
    raw("</button>");
    if (signed_in) {
        button(SAVE, i, m->saved ? "save selected" : "save",
               m->saved ? "Remove from My List" : "Add to My List");
        icon(m->saved ? "check" : "plus");
        raw("My List</button>");
    }
    if (!panel) control(DETAIL, i, "info", "More information", "info");
    raw("</div>");
}
static void hero(void) {
    nfeatures = count < 5 ? count : 5;
    if (!nfeatures) return;
    for (int i = 0; i < nfeatures; i++)
        features[i] = *items[0].art ? (count - 1 + i) % count : i;
    if (slide >= nfeatures) slide = 0;
    int i = features[slide];
    Movie *m = items + i;
    raw("<section class=hero aria-label=\"Featured titles\">");
    art(m, 0);
    raw("<article><div class=eyebrow>Featured ");
    raw(m->episode ? "Series" : "Movie");
    raw("</div><h1>");
    title(m);
    raw("</h1>");
    meta(m);
    if (*m->text) {
        raw("<p>");
        escaped(m->text);
        raw("</p>");
    }
    actions(i, 0);
    raw("</article>");
    if (nfeatures > 1) {
        raw("<div class=slider><div class=dots>");
        for (int k = 0; k < nfeatures; k++) {
            button(SLIDE, k, k == slide ? "active" : "", items[features[k]].title);
            raw("</button>");
        }
        raw("</div>");
        control(PREV, 0, "circle", "Previous featured title", "left");
        control(NEXT, 0, "circle", "Next featured title", "right");
        raw("</div>");
    }
    raw("</section>");
}
static void card(int i, int resume) {
    Movie *m = items + i;
    button(DETAIL, i, "card", m->title);
    raw("<span class=still>");
    art(m, 1);
    raw("<span class=cardtitle>");
    title(m);
    raw("</span>");
    if (m->saved) {
        raw("<span class=marked>");
        icon("check");
        raw("</span>");
    }
    if (m->delta && m->duration) {
        raw("<progress aria-label=\"Progress\" max=");
        num(m->duration);
        raw(" value=");
        num(m->delta);
        raw("></progress>");
    }
    raw("</span>");
    if (m->episode || resume) {
        raw("<span class=sub>");
        if (m->episode) episode(m);
        if (resume && m->duration > m->delta) {
            if (m->episode) raw(" · ");
            time_label(m->duration - m->delta);
            raw(" left");
        }
        raw("</span>");
    }
    raw("</button>");
}
static int matches(Movie *m, int which) {
    switch (which) {
    case MOVIES:
        return !m->episode;
    case SHOWS:
        return m->episode;
    case SAVED:
        return m->saved;
    case SEARCH:
        return contains(m->title, query) || contains(m->year, query) || contains(m->genre, query);
    case CONTINUE:
        return m->delta > 0;
    case SHORTS:
        return m->duration > 0 && m->duration < 300;
    case FANTASY:
        return contains(m->genre, "sci-fi") || contains(m->genre, "fantasy");
    default:
        return 1;
    }
}
static void filter(int which) {
    nitems = 0;
    for (int i = 0; i < count; i++)
        if (matches(items + i, which)) {
            int j = nitems++;
            if (which == CONTINUE) {
                while (j && items[indices[j - 1]].watched < items[i].watched) {
                    indices[j] = indices[j - 1];
                    j--;
                }
            }
            indices[j] = i;
        }
}
static void row(int which) {
    filter(which);
    if (!nitems) return;
    raw("<section class=row><div class=rowhead><h2>");
    raw(pages[which]);
    raw("</h2>");
    if (nitems > 3 || (which == RECENT && nitems > 1)) {
        button(VIEW, which, "view", 0);
        raw("View All");
        icon("right");
        raw("</button>");
    }
    raw("</div><div class=rail><div class=track id=row");
    num(which);
    put('>');
    for (int j = 0; j < nitems && j < 20; j++)
        card(indices[j], which == CONTINUE);
    raw("</div>");
    if (nitems > 1) {
        control(LEFT, which, "edge back", "Scroll left", "left");
        control(RIGHT, which, "edge forward", "Scroll right", "right");
    }
    raw("</div></section>");
}
static void empty(void) {
    raw("<div class=empty>");
    if (!count) {
        raw(scan_state == 1 ? "<h2>Scanning your library…</h2>"
                            : "<h2>Your library is empty</h2><p>Copy videos into the data folder. "
                              "Dim watches for changes.</p>");
    } else if (page == SAVED) {
        icon("list");
        raw("<h2>Save something for later</h2><p>Choose + My List on a title to keep it here.</p>");
        button(0, 0, "play", 0);
        raw("Browse Home</button></div>");
        return;
    } else if (page == SEARCH) {
        raw("<h2>No matches found</h2><p>Try another title, genre, or year.</p></div>");
        return;
    } else if (page == SHOWS)
        raw("<h2>No TV shows yet</h2><p>Use filenames like Show Name S01E01.mp4 in the data "
            "folder.</p>");
    else
        raw("<h2>No titles here yet</h2>");
    if (admin && scan_state != 1) {
        button(SCAN, 0, "save", 0);
        icon("refresh");
        raw("Rescan Library</button>");
    }
    raw("</div>");
}
static void render(void) {
    if (count && page == HOME) {
        hero();
        raw("<div class=rows>");
        row(CONTINUE);
        row(RECENT);
        filter(SAVED);
        if (nitems) row(SAVED);
        filter(SHOWS);
        if (nitems && nitems < count) row(SHOWS);
        filter(SHORTS);
        if (nitems >= 3 && nitems < count) row(SHORTS);
        filter(FANTASY);
        if (nitems >= 3 && nitems < count) row(FANTASY);
        raw("</div>");
    } else {
        filter(page);
        raw(page == SEARCH ? "<section class='gridPage results'>" : "<section class=gridPage>");
        raw("<h1>");
        raw(page == SEARCH ? (*query ? "Search Results" : "All Titles") : pages[page]);
        raw("</h1>");
        if (!nitems) empty();
        raw("<div class=grid>");
        for (int j = 0; j < nitems && j < limit; j++)
            card(indices[j], page == CONTINUE);
        raw("</div>");
        if (nitems > limit) {
            button(MORE, 0, "save more", 0);
            raw("Show More</button>");
        }
        raw("</section>");
    }
    raw("<footer>");
    button(SETTINGS, 0, "", 0);
    raw(signed_in ? "Manage Library</button>" : "About Dim</button>");
    if (count && *items[count - 1].art)
        raw("<a href=/credits.html>Open films by Blender Studio</a>");
    raw("<a href=/source.tar.gz download>Source code</a></footer>");
    flush(0);
}
static void details(int i) {
    detail = i;
    Movie *m = items + i;
    raw("<div class=cover>");
    art(m, 0);
    control(CLOSE, 0, "circle dismiss", "Close details", "close");
    raw("</div><article><h2>");
    escaped(m->title);
    raw("</h2>");
    meta(m);
    if (*m->text) {
        raw("<p>");
        escaped(m->text);
        raw("</p>");
    }
    actions(i, 1);
    if (m->delta) {
        button(RESTART, i, "link", 0);
        raw("Play from beginning</button>");
    }
    if (m->episode) {
        raw("<h3>Episodes</h3><div class=episodes>");
        int n = 0;
        for (int j = 0; j < count; j++)
            if (items[j].episode && same(m->title, items[j].title)) {
                int k = n++;
                while (k) {
                    Movie *prev = items + indices[k - 1];
                    if (prev->season < items[j].season ||
                        (prev->season == items[j].season && prev->episode < items[j].episode))
                        break;
                    indices[k] = indices[k - 1];
                    k--;
                }
                indices[k] = j;
            }
        for (int k = 0; k < n; k++) {
            int j = indices[k];
            button(DETAIL, j, i == j ? "selected" : "", 0);
            episode(items + j);
            raw("</button>");
        }
        raw("</div>");
    }
    if (*m->art) raw("<a class=credit href=/credits.html>© Blender Foundation · Film credits</a>");
    if (admin && !*m->art) {
        raw("<button class=link data-find=");
        num(m->id);
        raw(" data-match=\"");
        escaped(m->external);
        raw("\">");
        raw(*m->external ? "Edit metadata match" : "Find metadata");
        raw("</button>");
    }
    raw("</article>");
    flush(1);
}
static void settings(void) {
    detail = -1;
    control(CLOSE, 0, "circle dismiss", "Close settings", "close");
    raw("<article class=settings><h2>My Library</h2><p>");
    int local = 0;
    while (local < count && !*items[local].art)
        local++;
    num(local);
    raw(local == 1 ? " local video" : " local videos");
    if (local < count) {
        raw(" and ");
        num(count - local);
        raw(count - local == 1 ? " open film" : " open films");
    }
    raw(". ");
    raw("Dim watches the library for changes.</p>");
    if (count == MAX_ITEMS) raw("<p>Showing the first 10,000 files.</p>");
    raw("<div class=accountActions>");
    if (signed_in)
        raw("<button class=play id=manage>My account</button>");
    else
        raw("<button class=play data-login>Sign in</button>");
    if (admin) {
        button(SCAN, 0, "save", 0);
        icon("refresh");
        raw("Rescan Library</button>");
    }
    if (signed_in) raw("<button class=save id=logout>Sign out</button>");
    raw("</div><h3>Install Dim</h3><p>Use Install "
        "app or Add to Home Screen in "
        "your browser menu. Playback requires the local server.</p>");
    button(INSTALL, 0, "save install", 0);
    raw("Install App</button>");
    raw("<div class=credits><a href=/credits.html>Film credits</a><a href=/source.tar.gz "
        "download>Source code</a></div></article>");
    flush(1);
}
EXPORT(buffer) char *buffer(void) { return data; }
EXPORT(capacity) int capacity(void) { return sizeof data; }
EXPORT(searchBuffer) char *search_buffer(void) { return query; }
EXPORT(search) void search(void) {
    limit = PAGE_SIZE;
    render();
}
EXPORT(load) int load(int size) {
    if (size < 2 || size >= (int)sizeof data) return -1;
    scan_state = data[0] - '0';

    data[size] = 0;
    count = 0;
    for (char *p = data + 2; *p && count < MAX_ITEMS;) {
        char *f[16];
        for (int k = 0; k < 16; k++) {
            f[k] = p;
            while (*p && *p != '\t' && *p != '\n')
                p++;
            if (*p != (k == 15 ? '\n' : '\t')) return -1;
            *p++ = 0;
        }
        Movie *m = items + count++;
        m->id = number(f[0]);
        m->title = f[1];
        m->year = f[2];
        m->genre = f[3];
        m->text = f[4];
        m->season = number(f[5]);
        m->episode = number(f[6]);
        m->captions = number(f[7]);
        m->duration = number(f[8]);
        m->height = number(f[9]);
        m->art = f[10];
        m->saved = number(f[11]);
        m->delta = number(f[12]);
        m->watched = number(f[13]);
        m->version = f[14];
        m->external = f[15];
    }
    detail = -1;
    render();
    if (scan_state == 2) notify("Some files could not be scanned. Check the server logs.");
    return 0;
}
EXPORT(saved) void saved(int id, int value) {
    for (int i = 0; i < count; i++)
        if (items[i].id == id) items[i].saved = value;
    render();
    if (detail >= 0) details(detail);
    notify(value ? "Added to My List" : "Removed from My List");
}
EXPORT(progress) void progress(int at, int duration, int force, int timestamp) {
    if (!signed_in || playing < 0) return;
    Movie *m = items + playing;
    if (duration > 0) m->duration = duration;
    if (at <= 0 && !force) return;
    int pos = (m->duration && at >= m->duration - 1) ? 0 : at;
    int diff = pos - m->delta;
    if (!diff || (!force && diff < 10 && diff > -10)) return;
    m->delta = pos;
    m->watched = timestamp;
    write_value(0, m->id, pos);
}
EXPORT(stopped) void stopped(void) {
    playing = -1;
    render();
}
EXPORT(error) void playback_error(int code) {
    if (playing < 0) return;
    static const char *messages[] = {"Your browser could not play this video.",
                                     "Preparing an MP4 copy…",
                                     "Conversion failed. Check the file and try again.",
                                     "Another title is being converted. Try again later.",
                                     "The server is unavailable. Reconnect and try again."};
    raw("<p>");
    raw(messages[code]);
    raw("</p>");
    if (code != 1 && code != 4) {
        button(CONVERT, playing, "play", 0);
        raw("Convert to MP4</button>");
    }
    flush(2);
}
EXPORT(act) void act(int a, int i) {
    if (a <= SEARCH || a == VIEW) {
        page = a == VIEW ? i : a;
        if (page < 0 || page > ALL) page = HOME;
        *query = 0;
        slide = 0;
        limit = PAGE_SIZE;
        navigate(page);
        render();
        return;
    }
    if (i < 0 || (i >= count && (a == DETAIL || a == PLAY || a == SAVE || a == RESTART))) return;
    switch (a) {
    case DETAIL:
        details(i);
        break;
    case RESTART:
    case PLAY:
        detail = -1;
        close_view(0);
        playing = i;
        play(items[i].id, a == RESTART ? 0 : items[i].delta, items[i].captions, items[i].title);
        break;
    case SAVE:
        if (signed_in) write_value(1, items[i].id, !items[i].saved);
        break;
    case PREV:
    case NEXT:
    case SLIDE:
        if (!nfeatures) return;
        slide = a == SLIDE ? i : (slide + nfeatures + (a == NEXT ? 1 : -1)) % nfeatures;
        hero();
        flush(3);
        break;
    case LEFT:
    case RIGHT:
        scroll_row(i, a == LEFT ? -1 : 1);
        break;
    case CLOSE:
        detail = -1;
        close_view(0);
        break;
    case STOP:
        close_view(1);
        break;
    case SETTINGS:
        settings();
        break;
    case SCAN:
        detail = -1;
        close_view(0);
        refresh();
        break;
    case MORE:
        limit += PAGE_SIZE;
        render();
        break;
    case CONVERT:
        if (playing >= 0) convert(items[playing].id);
        break;
    case INSTALL:
        install();
        break;
    }
}

// Use the lower rendition to start, and reserve more headroom on an upshift.
// Both renditions use a common four-second segment clock.
EXPORT(role) void role(int flag, int logged_in) {
    admin = flag;
    signed_in = logged_in;
}
EXPORT(quality) int quality(int kbps, int high, int buffered, int previous, int preference) {
    if (preference) return preference == 2;
    if (buffered < 3) return 0;
    return kbps > (high + 128) * (previous ? 11 : 15) / 10;
}
