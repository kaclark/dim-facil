// Active report section and launch-film transport in freestanding C.
#define EXPORT(name) __attribute__((export_name(#name)))
static const int seconds[] = {0, 4, 10, 16, 22, 26};
enum { scenes = sizeof(seconds) / sizeof(seconds[0]) };

EXPORT(seek) int seek(unsigned index) {
    return index < scenes ? seconds[index] : 0;
}

EXPORT(scene) int scene(double time) {
    int i = 0;
    while (i + 1 < scenes && time >= seconds[i + 1]) i++;
    return i;
}

// The host reports section positions. Keep the last heading above the
// reading line highlighted, even when the article ends before it reaches it.
static int current;
EXPORT(begin) void begin(void) { current = 0; }
EXPORT(section) int section(int i, double top, double line, int at_end) {
    if (top <= line || at_end) current = i;
    return current;
}
EXPORT(progress) int progress(double scroll, double extent) {
    if (extent <= 0 || scroll >= extent) return 1000;
    if (scroll < 0) return 0;
    return (int)(1000.0 * scroll / extent);
}
