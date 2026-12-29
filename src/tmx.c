// tmx.c: see tmx.h. Reads what Tiled writes: layer data as CSV, Base64 (plain, zlib, gzip) or <tile> elements, layers inside of groups too.
// Tile numbers are those of tiled2vircon: the id minus the map's first id; an empty place (0) becomes 0 as well.
// At the end, the .vmap files that are made of such a layer.
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "tmx.h"

static int wrong(char *error, size_t size, const char *format, ...)
{
    va_list a;
    va_start(a, format);
    if (error && size) vsnprintf(error, size, format, a);
    va_end(a);
    return -1;
}

// ---- inflate (RFC 1951), after Mark Adler's puff ----
typedef struct { const unsigned char *in; size_t n, at; unsigned char *out; size_t size, made; unsigned bits; int have; } Inflate;
typedef struct { short count[16], symbol[288]; } Huffman;

static int bits(Inflate *s, int need)
{
    unsigned v = s->bits;
    while (s->have < need) {
        if (s->at == s->n) return -1;
        v |= (unsigned)s->in[s->at++] << s->have;
        s->have += 8;
    }
    s->bits = v >> need;
    s->have -= need;
    return (int)(v & ((1u << need) - 1));
}
static int decode(Inflate *s, const Huffman *h)
{
    int code = 0, first = 0, index = 0;
    for (int len = 1; len <= 15; len++) {
        int b = bits(s, 1);
        if (b < 0) return -1;
        code |= b;
        if (code - h->count[len] < first) return h->symbol[index + (code - first)];
        index += h->count[len];
        first = (first + h->count[len]) << 1;
        code <<= 1;
    }
    return -1;
}
static int construct(Huffman *h, const short *length, int n)
{
    short offs[16];
    int left = 1;
    memset(h->count, 0, sizeof h->count);
    for (int i = 0; i < n; i++) h->count[length[i]]++;
    if (h->count[0] == n) return 0;
    for (int len = 1; len <= 15; len++) if ((left = (left << 1) - h->count[len]) < 0) return -1;
    offs[1] = 0;
    for (int len = 1; len < 15; len++) offs[len + 1] = (short)(offs[len] + h->count[len]);
    for (int i = 0; i < n; i++) if (length[i]) h->symbol[offs[length[i]]++] = (short)i;
    return left;
}
static int codes(Inflate *s, const Huffman *lencode, const Huffman *distcode)
{
    static const short lens[29] = { 3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258 };
    static const short lext[29] = { 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0 };
    static const short dists[30] = { 1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577 };
    static const short dext[30] = { 0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13 };
    for (;;) {
        int symbol = decode(s, lencode), extra;
        if (symbol < 0) return -1;
        if (symbol == 256) return 0;
        if (symbol < 256) {
            if (s->made == s->size) return -1;
            s->out[s->made++] = (unsigned char)symbol;
            continue;
        }
        if ((symbol -= 257) >= 29 || (extra = bits(s, lext[symbol])) < 0) return -1;
        size_t len = (size_t)(lens[symbol] + extra);
        if ((symbol = decode(s, distcode)) < 0 || symbol >= 30 || (extra = bits(s, dext[symbol])) < 0) return -1;
        size_t dist = (size_t)(dists[symbol] + extra);
        if (dist > s->made || len > s->size - s->made) return -1;
        for (; len; len--, s->made++) s->out[s->made] = s->out[s->made - dist];
    }
}
static int inflate_into(const unsigned char *in, size_t n, unsigned char *out, size_t size)      // 0 if exactly `size` bytes came out
{
    Inflate s = { in, n, 0, out, size, 0, 0, 0 };
    Huffman lencode, distcode;
    short length[320];
    int last;
    do {
        last = bits(&s, 1);
        int type = bits(&s, 2);
        if (last < 0 || type < 0 || type == 3) return -1;
        if (type == 0) {
            s.bits = 0; s.have = 0;
            if (s.n - s.at < 4) return -1;
            size_t len = s.in[s.at] | (size_t)s.in[s.at + 1] << 8;
            s.at += 4;
            if (len > s.n - s.at || len > s.size - s.made) return -1;
            memcpy(s.out + s.made, s.in + s.at, len);
            s.at += len; s.made += len;
            continue;
        }
        int nlen = 288, ndist = 30;
        if (type == 1) {
            for (int i = 0; i < 288; i++) length[i] = i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8;
            for (int i = 0; i < 30; i++) length[288 + i] = 5;
        } else {
            static const short order[19] = { 16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15 };
            nlen = bits(&s, 5); ndist = bits(&s, 5);
            int ncode = bits(&s, 4), i = 0;
            if (nlen < 0 || ndist < 0 || ncode < 0) return -1;
            nlen += 257; ndist += 1; ncode += 4;
            if (nlen > 286 || ndist > 30) return -1;
            for (; i < ncode; i++) { int b = bits(&s, 3); if (b < 0) return -1; length[order[i]] = (short)b; }
            for (; i < 19; i++) length[order[i]] = 0;
            if (construct(&lencode, length, 19) != 0) return -1;
            for (i = 0; i < nlen + ndist;) {
                int symbol = decode(&s, &lencode), len = 0, times;
                if (symbol < 0) return -1;
                if (symbol < 16) { length[i++] = (short)symbol; continue; }
                if (symbol == 16) { if (i == 0) return -1; len = length[i - 1]; times = bits(&s, 2) + 3; if (times < 3) return -1; }
                else { times = bits(&s, symbol == 17 ? 3 : 7); if (times < 0) return -1; times += symbol == 17 ? 3 : 11; }
                if (i + times > nlen + ndist) return -1;
                while (times--) length[i++] = (short)len;
            }
            if (length[256] == 0) return -1;
        }
        int left = construct(&lencode, length, nlen);
        if (left < 0 || (left > 0 && nlen - lencode.count[0] != 1)) return -1;
        left = construct(&distcode, length + nlen, ndist);
        if (left < 0 || (left > 0 && type == 2 && ndist - distcode.count[0] != 1)) return -1;
        if (codes(&s, &lencode, &distcode) < 0) return -1;
    } while (!last);
    return s.made == size ? 0 : -1;
}

// ---- the XML, as far as a map needs it: tags one after the other, and their attributes ----
typedef struct { const char *name, *attributes, *end; int n, closing, empty; } Tag;     // <name attributes>end

static const char *next_tag(const char *p, Tag *t)      // the tag at or after p; NULL at the end of the file
{
    for (;;) {
        if (!(p = strchr(p, '<'))) return NULL;
        if (!strncmp(p, "<!--", 4)) { if (!(p = strstr(p + 4, "-->"))) return NULL; continue; }
        if (p[1] == '?' || p[1] == '!') { if (!(p = strchr(p, '>'))) return NULL; continue; }
        break;
    }
    t->closing = *++p == '/';
    if (t->closing) p++;
    t->name = p;
    while (*p && !strchr(" \t\r\n/>", *p)) p++;
    t->n = (int)(p - t->name);
    t->attributes = p;
    for (char quote = 0; *p && (quote || *p != '>'); p++)
        if (quote) { if (*p == quote) quote = 0; }
        else if (*p == '"' || *p == '\'') quote = *p;
    if (!*p) return NULL;
    t->empty = p[-1] == '/';
    return t->end = p + 1;
}
static int is(const Tag *t, const char *name) { return t->n == (int)strlen(name) && !strncmp(t->name, name, (size_t)t->n); }
static char *attribute(const Tag *t, const char *name)      // a new string, with &amp; and the like replaced; NULL if it is not there
{
    size_t n = strlen(name);
    for (const char *p = t->attributes; p < t->end - 1;) {
        while (p < t->end && strchr(" \t\r\n", *p)) p++;
        const char *key = p;
        while (p < t->end - 1 && !strchr("= \t\r\n/>", *p)) p++;
        size_t have = (size_t)(p - key);
        while (p < t->end && strchr(" \t\r\n", *p)) p++;
        if (*p != '=') { p++; continue; }
        for (p++; p < t->end && strchr(" \t\r\n", *p);) p++;
        char quote = *p++;
        const char *from = p;
        while (p < t->end && *p != quote) p++;
        if (have == n && !strncmp(key, name, n)) {
            char *s = malloc((size_t)(p - from) + 1), *to = s;
            if (!s) return NULL;
            while (from < p) {
                static const struct { const char *is, *means; } entity[] = { { "&amp;", "&" }, { "&lt;", "<" }, { "&gt;", ">" }, { "&quot;", "\"" }, { "&apos;", "'" } };
                size_t e = 0;
                while (e < 5 && strncmp(from, entity[e].is, strlen(entity[e].is))) e++;
                if (e < 5) { *to++ = *entity[e].means; from += strlen(entity[e].is); }
                else *to++ = *from++;
            }
            *to = 0;
            return s;
        }
        p++;
    }
    return NULL;
}
static int number(const Tag *t, const char *name, int otherwise)
{
    char *s = attribute(t, name);
    int v = s ? atoi(s) : otherwise;
    free(s);
    return v;
}

static int put(TmxLayer *l, size_t *made, unsigned id)
{
    if (*made >= (size_t)l->width * (size_t)l->height) return -1;
    if (id & 0xF0000000u) { l->flipped++; id &= 0x0FFFFFFFu; }
    l->tiles[(*made)++] = id < (unsigned)l->first ? 0 : id - (unsigned)l->first;
    return 0;
}

static int layer_data(const char *p, TmxLayer *l, char *error, size_t size)     // p: after <layer ...>
{
    size_t want = (size_t)l->width * (size_t)l->height, made = 0;
    Tag t;
    while ((p = next_tag(p, &t)) && !(t.closing && is(&t, "layer")) && !is(&t, "data")) {}
    if (!p || t.closing) return wrong(error, size, "layer \"%s\" has no <data>", l->name);
    char *encoding = attribute(&t, "encoding"), *compression = attribute(&t, "compression");
    int result = 0;
    const char *stop = strstr(p, "</data>");
    if (!stop) stop = p + strlen(p);
    if (!encoding) {
        while ((p = next_tag(p, &t)) && is(&t, "tile")) {
            char *gid = attribute(&t, "gid");
            if (put(l, &made, gid ? (unsigned)strtoul(gid, NULL, 10) : 0) < 0) made = want + 1;
            free(gid);
            if (made > want) break;
        }
        if (p && is(&t, "chunk")) result = wrong(error, size, "the map is infinite: turn off Infinite in Tiled's map properties");
    } else if (strstr(p, "<chunk") && strstr(p, "<chunk") < stop) {
        result = wrong(error, size, "the map is infinite: turn off Infinite in Tiled's map properties");
    } else if (!strcmp(encoding, "csv")) {
        while (p < stop) {
            if (*p < '0' || *p > '9') { p++; continue; }
            char *end;
            if (put(l, &made, (unsigned)strtoul(p, &end, 10)) < 0) { made = want + 1; break; }
            p = end;
        }
    } else if (!strcmp(encoding, "base64")) {
        unsigned char *raw = malloc((size_t)(stop - p) + 4), *all = malloc(want * 4 + 1);
        size_t n = 0;
        unsigned group = 0;
        int have = 0;
        if (!raw || !all) result = wrong(error, size, "not enough memory");
        else {
            for (; p < stop; p++) {
                static const char digits[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
                const char *d = *p ? strchr(digits, *p) : NULL;
                if (!d) continue;
                group = group << 6 | (unsigned)(d - digits);
                if ((have += 6) >= 8) raw[n++] = (unsigned char)(group >> (have -= 8));
            }
            if (!compression || !*compression) {
                if (n == want * 4) memcpy(all, raw, n); else result = wrong(error, size, "layer \"%s\" has %u tiles, not %d x %d", l->name, (unsigned)(n / 4), l->width, l->height);
            } else if (!strcmp(compression, "zlib")) {
                if (n < 6 || inflate_into(raw + 2, n - 2, all, want * 4)) result = wrong(error, size, "the zlib data of layer \"%s\" is damaged", l->name);
            } else if (!strcmp(compression, "gzip")) {
                size_t at = 10;
                if (n > 18 && raw[3] & 4) at += 2 + (raw[10] | (size_t)raw[11] << 8);
                for (int flag = 8; flag <= 16; flag *= 2) if (n > 18 && raw[3] & flag) { while (at < n && raw[at]) at++; at++; }
                if (n > 18 && raw[3] & 2) at += 2;
                if (n <= 18 || at >= n || inflate_into(raw + at, n - at, all, want * 4)) result = wrong(error, size, "the gzip data of layer \"%s\" is damaged", l->name);
            } else result = wrong(error, size, "layer \"%s\" is compressed with %s: set Tile Layer Format to CSV in Tiled's map properties", l->name, compression);
            if (!result) for (size_t i = 0; i < want; i++) put(l, &made, all[4 * i] | (unsigned)all[4 * i + 1] << 8 | (unsigned)all[4 * i + 2] << 16 | (unsigned)all[4 * i + 3] << 24);
        }
        free(raw); free(all);
    } else result = wrong(error, size, "layer \"%s\" has data of an unknown kind (%s): set Tile Layer Format to CSV in Tiled's map properties", l->name, encoding);
    free(encoding); free(compression);
    if (result) return result;
    if (made > want) return wrong(error, size, "layer \"%s\" has more tiles than %d x %d", l->name, l->width, l->height);
    if (made < want) return wrong(error, size, "layer \"%s\" has %u tiles, not %d x %d", l->name, (unsigned)made, l->width, l->height);
    return 0;
}

static int find(const char *path, const char *want, int index, TmxLayer *out, char *error, size_t size)
{
    char names[256] = "", *text = NULL;
    TmxLayer map = { 0, 0, 0, 0, 0, 0, NULL, NULL };
    int result = -1, number_of = 0, root = 0;
    Tag t;
    if (error && size) *error = 0;
    memset(out, 0, sizeof *out);
    FILE *f = fopen(path, "rb");
    if (!f) return wrong(error, size, "cannot open \"%s\"", path);
    size_t n = 0, room = 0, got;
    do {
        char *more = realloc(text, (room = room ? room * 2 : 65536) + 1);
        if (!more) { free(text); fclose(f); return wrong(error, size, "not enough memory"); }
        text = more;
        got = fread(text + n, 1, room - n, f);
        n += got;
    } while (n == room);
    fclose(f);
    text[n] = 0;
    for (const char *p = text; (p = next_tag(p, &t));) {
        if (t.closing) continue;
        if (!root) {
            if (!is(&t, "map")) break;
            root = 1;
            map.width = number(&t, "width", 0); map.height = number(&t, "height", 0);
            map.tile_width = number(&t, "tilewidth", 0); map.tile_height = number(&t, "tileheight", 0);
            if (number(&t, "infinite", 0)) { wrong(error, size, "the map is infinite: turn off Infinite in Tiled's map properties"); goto done; }
            if (map.width <= 0 || map.height <= 0 || map.width > 0x100000 / map.height) { wrong(error, size, "a map of %d x %d tiles", map.width, map.height); goto done; }
        } else if (is(&t, "tileset")) {
            int first = number(&t, "firstgid", 1);
            if (!map.first || first < map.first) map.first = first;
        } else if (is(&t, "layer")) {
            char *name = attribute(&t, "name");
            if (want ? name && !strcmp(name, want) : number_of == index) {
                if (!map.first) map.first = 1;
                map.name = name ? name : calloc(1, 1);
                map.tiles = calloc((size_t)map.width * (size_t)map.height, sizeof *map.tiles);
                if (!map.name || !map.tiles) wrong(error, size, "not enough memory"); else result = layer_data(p, &map, error, size);
                if (result) tmx_free(&map); else *out = map;
                goto done;
            }
            size_t used = strlen(names);
            if (used < sizeof names - 1) snprintf(names + used, sizeof names - used, "%s\"%s\"", used ? ", " : "", name ? name : "");
            free(name);
            number_of++;
        }
    }
    if (!root) wrong(error, size, "\"%s\" is not a Tiled map (.tmx)", path);
    else if (!number_of) wrong(error, size, "\"%s\" has no tile layer", path);
    else if (want) wrong(error, size, "\"%s\" has no layer \"%s\"; it has %s", path, want, names);
done:
    free(text);
    return result;
}

int tmx_read(const char *path, const char *layer, TmxLayer *out, char *error, size_t size) { return find(path, layer, 0, out, error, size); }
int tmx_read_index(const char *path, int index, TmxLayer *out, char *error, size_t size) { return find(path, NULL, index, out, error, size); }
void tmx_free(TmxLayer *l) { free(l->name); free(l->tiles); l->name = NULL; l->tiles = NULL; }

// ---- .vmap: the tiles alone, as little-endian words ----
#define MOST_TILES 0x100000
#define CSV_ONLY " (tiled2vircon needs a map whose Tile Layer Format is CSV in Tiled's map properties)"

int vmap_named(const char *path)
{
    size_t n = strlen(path);
    if (n < 5) return 0;
    for (int i = 0; i < 5; i++) if ((path[n - 5 + (size_t)i] | (i ? 32 : 0)) != ".vmap"[i]) return 0;
    return 1;
}
const char *vmap_size(const char *p, int *width, int *height)
{
    int *size[2] = { width, height };
    *width = *height = 0;
    for (int i = 0; ; i++) {
        while (*p == ' ' || *p == '\t' || *p == '\r') p++;
        if (i == 2 || *p < '0' || *p > '9') return p;
        long v = 0;
        for (; *p >= '0' && *p <= '9'; p++) if (v <= MOST_TILES) v = v * 10 + (*p - '0');
        if (v < 1 || v > MOST_TILES || *p == '.' || *p == '_' || ((*p | 32) >= 'a' && (*p | 32) <= 'z')) return NULL;
        *size[i] = (int)v;
    }
}
int vmap_read(const char *path, int width, int height, TmxLayer *out, char *error, size_t size)
{
    if (error && size) *error = 0;
    memset(out, 0, sizeof *out);
    FILE *f = fopen(path, "rb");
    if (!f) return wrong(error, size, "cannot open \"%s\"", path);
    long bytes = fseek(f, 0, SEEK_END) ? -1 : ftell(f);
    int result = -1, count = 0;
    unsigned char *raw = NULL;
    if (bytes < 0 || fseek(f, 0, SEEK_SET)) wrong(error, size, "cannot read \"%s\"", path);
    else if (!bytes || bytes % 4) wrong(error, size, "\"%s\" is not a .vmap: it has %ld bytes, and a .vmap has 4 for each tile", path, bytes);
    else if (bytes / 4 > MOST_TILES) wrong(error, size, "\"%s\" has more than %d tiles", path, MOST_TILES);
    else if (count = (int)(bytes / 4), width <= 0)
        wrong(error, size, "a .vmap does not say how wide the map is: write its width in tiles after the file (\"%s\" has %d tiles)", path, count);
    else if (height > 0 && (count % width || count / width != height)) wrong(error, size, "\"%s\" has %d tiles, not %d x %d" CSV_ONLY, path, count, width, height);
    else if (count % width) wrong(error, size, "\"%s\" has %d tiles, not rows of %d" CSV_ONLY, path, count, width);
    else if (!(raw = malloc((size_t)bytes)) || !(out->tiles = malloc((size_t)count * sizeof *out->tiles)) || !(out->name = calloc(1, 1)))
        wrong(error, size, "not enough memory");
    else if (fread(raw, 1, (size_t)bytes, f) != (size_t)bytes) wrong(error, size, "cannot read \"%s\"", path);
    else result = 0;
    fclose(f);
    if (result) { free(raw); tmx_free(out); return result; }
    out->width = width; out->height = count / width;
    for (int i = 0; i < count; i++) {
        const unsigned char *b = raw + 4 * (size_t)i;
        unsigned v = b[0] | (unsigned)b[1] << 8 | (unsigned)b[2] << 16 | (unsigned)b[3] << 24;
        // tiled2vircon does not know Tiled's flip marks: 0 is what it makes of a tile with bit 31, and the others stay in the number. They go,
        // as in put(). A number below 0 is no such tile (another tool may write -1 for an empty place).
        if (!(v & 0x80000000u) && v & 0x70000000u) { v &= 0x0FFFFFFFu; out->flipped++; }
        out->tiles[i] = v;
    }
    free(raw);
    return 0;
}
