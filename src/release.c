// See release.h. After the update checks of RadSurf and vitayt.
#include "release.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

// ---------------------------------------------------------------- JSON
// Nothing is built: a value is a pointer to its first character, and NULL
// stands for one that is missing or broken.

#define DEEPEST 64

static const char *space(const char *p)
{
    while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n')
        p++;
    return p;
}

static const char *past(const char *p, int depth);

// p is after '{' or '['. Returns what follows the closing one.
static const char *past_all(const char *p, char close, int depth)
{
    p = space(p);
    if (*p == close)
        return p + 1;
    for (;;) {
        if (close == '}') {
            p = space(p);
            if (*p != '"' || !(p = past(p, depth)))
                return NULL;
            p = space(p);
            if (*p++ != ':')
                return NULL;
        }
        if (!(p = past(p, depth)))
            return NULL;
        p = space(p);
        if (*p == close)
            return p + 1;
        if (*p++ != ',')
            return NULL;
    }
}

// What follows the value at p.
static const char *past(const char *p, int depth)
{
    p = space(p);
    if (depth > DEEPEST)
        return NULL;
    if (*p == '{' || *p == '[')
        return past_all(p + 1, *p == '{' ? '}' : ']', depth + 1);
    if (*p == '"') {
        for (p++; *p != '"'; p++)
            if (!*p || (*p == '\\' && !*++p))
                return NULL;
        return p + 1;
    }
    const char *q = p;
    while (isalnum((unsigned char)*q) || *q == '-' || *q == '+' || *q == '.')
        q++;
    return q > p ? q : NULL;
}

// The first element of an array, or the one after p; NULL at the end.
static const char *element(const char *array, const char *p)
{
    if (!p) {
        if (!array || *(array = space(array)) != '[')
            return NULL;
        p = space(array + 1);
        return *p && *p != ']' && past(p, 0) ? p : NULL;
    }
    p = past(p, 0);
    if (!p || *(p = space(p)) != ',')
        return NULL;
    p = space(p + 1);
    return past(p, 0) ? p : NULL;
}

static const char *member(const char *object, const char *name)
{
    const size_t n = strlen(name);
    if (!object || *(object = space(object)) != '{')
        return NULL;
    const char *p = space(object + 1);
    while (*p == '"') {
        const int hit = strncmp(p + 1, name, n) == 0 && p[n + 1] == '"';
        if (!(p = past(p, 0)) || *(p = space(p)) != ':')
            return NULL;
        p = space(p + 1);
        if (hit)
            return p;
        if (!(p = past(p, 0)) || *(p = space(p)) != ',')
            return NULL;
        p = space(p + 1);
    }
    return NULL;
}

static int hex4(const char *p, unsigned *u)
{
    *u = 0;
    for (int i = 0; i < 4; i++) {
        if (!isxdigit((unsigned char)p[i]))
            return 0;
        const int c = tolower((unsigned char)p[i]);
        *u = *u << 4 | (unsigned)(c <= '9' ? c - '0' : c - 'a' + 10);
    }
    return 1;
}

static size_t to_utf8(unsigned u, char *o)
{
    if (u < 0x80) {
        o[0] = (char)u;
        return 1;
    }
    size_t n = u < 0x800 ? 2 : u < 0x10000 ? 3 : 4;
    for (size_t i = n - 1; i > 0; i--, u >>= 6)
        o[i] = (char)(0x80 | (u & 0x3f));
    o[0] = (char)((n == 2 ? 0xc0 : n == 3 ? 0xe0 : 0xf0) | u);
    return n;
}

// A string value, cut to fit (never inside a character). Returns 1 when it
// was whole.
static int text(const char *p, char *out, size_t cap)
{
    size_t used = 0;
    out[0] = '\0';
    if (!p || *p != '"')
        return 0;
    for (p++; *p && *p != '"';) {
        char o[4];
        size_t n = 1;
        if (*p == '\\') {
            unsigned u, low;
            p++;
            switch (*p) {
            case 'n': o[0] = '\n'; p++; break;
            case 't': o[0] = '\t'; p++; break;
            case 'r': o[0] = '\r'; p++; break;
            case 'b': case 'f': o[0] = ' '; p++; break;
            case 'u':
                if (!hex4(p + 1, &u))
                    return 0;
                p += 5;
                if (u >= 0xd800 && u < 0xdc00 && p[0] == '\\' && p[1] == 'u' && hex4(p + 2, &low) &&
                    low >= 0xdc00 && low < 0xe000) {
                    u = 0x10000 + ((u - 0xd800) << 10) + (low - 0xdc00);
                    p += 6;
                }
                n = to_utf8(u ? u : ' ', o);
                break;
            case '\0': return 0;
            default:  o[0] = *p++; break;
            }
        } else {
            o[0] = *p++;
            while (n < 4 && ((unsigned char)*p & 0xc0) == 0x80)
                o[n++] = *p++;
        }
        if (used + n >= cap)
            return 0;
        memcpy(out + used, o, n);
        out[used += n] = '\0';
    }
    return 1;
}

// ---------------------------------------------------------------- versions

static const char *bare(const char *v)
{
    return *v == 'v' || *v == 'V' ? v + 1 : v;
}

int release_newer(const char *a, const char *b)
{
    a = bare(a);
    b = bare(b);
    for (;;) {
        const int more_a = isdigit((unsigned char)*a), more_b = isdigit((unsigned char)*b);
        if (!more_a && !more_b)
            return 0;
        char *ea = (char *)a, *eb = (char *)b;
        const long x = more_a ? strtol(a, &ea, 10) : 0, y = more_b ? strtol(b, &eb, 10) : 0;
        if (x != y)
            return x > y;
        a = *ea == '.' ? ea + 1 : "";
        b = *eb == '.' ? eb + 1 : "";
    }
}

int release_pick(const char *json, const char *local, struct release *out)
{
    const char *best = NULL;
    out->version[0] = '\0';
    for (const char *r = element(json, NULL); r; r = element(json, r)) {
        char tag[sizeof(out->version)], url[sizeof(out->url)] = "";
        const char *draft = member(r, "draft");
        if (!text(member(r, "tag_name"), tag, sizeof(tag)) || !isdigit((unsigned char)*bare(tag)) ||
            (draft && strncmp(draft, "true", 4) == 0))
            continue;
        const char *assets = member(r, "assets");
        for (const char *a = element(assets, NULL); a; a = element(assets, a)) {
            char name[256];
            if (!text(member(a, "name"), name, sizeof(name)))
                continue;
            const size_t n = strlen(name);
            if (n > 4 && strcasecmp(name + n - 4, ".ipk") == 0 &&
                text(member(a, "browser_download_url"), url, sizeof(url)) &&
                strncmp(url, "https://", 8) == 0)
                break;
            url[0] = '\0';
        }
        if (!url[0] || !release_newer(tag, best ? out->version : local))
            continue;
        best = r;
        strcpy(out->version, bare(tag));
        strcpy(out->url, url);
    }
    if (!best)
        return 0;
    text(member(best, "body"), out->notes, sizeof(out->notes));
    return 1;
}

// ---------------------------------------------------------------- notes

static size_t line_length(const char *p)
{
    size_t n = strcspn(p, "\n");
    while (n > 0 && isspace((unsigned char)p[n - 1]))
        n--;
    return n;
}

static const char *next_line(const char *p)
{
    p += strcspn(p, "\n");
    return *p ? p + 1 : p;
}

// "## Title", or a line that is all bold.
static int heading(const char *p)
{
    while (*p == ' ')
        p++;
    const size_t n = line_length(p);
    return *p == '#' || (n > 4 && strncmp(p, "**", 2) == 0 && strncmp(p + n - 2, "**", 2) == 0);
}

void release_text(const char *notes, char *out, size_t cap)
{
    static const char *const title[] = { "what's new", "what\xe2\x80\x99s new" };
    const char *from = notes, *end = notes + strlen(notes);
    for (const char *l = notes; *l; l = next_line(l)) {
        int hit = 0;
        const size_t n = strcspn(l, "\n");
        for (int t = 0; t < 2; t++)
            for (size_t i = 0; i + strlen(title[t]) <= n; i++)
                hit |= strncasecmp(l + i, title[t], strlen(title[t])) == 0;
        if (!hit)
            continue;
        from = end = next_line(l);
        while (*end && !heading(end))
            end = next_line(end);
        break;
    }
    size_t used = 0;
    int gap = 0;                // an empty line is due, before the next text
    for (const char *l = from; l < end; l = next_line(l)) {
        const char *p = l + strspn(l, " \t"), *stop = l + line_length(l);
        if (p >= stop) {
            gap = used > 0;
            continue;
        }
        int item = 0;
        if (*p == '#')
            p += strspn(p, "# ");
        else if ((*p == '-' || *p == '*') && p[1] == ' ') {
            item = 1;
            p += 2;
        }
        if (used + (size_t)(stop - p) + 8 > cap)
            break;
        if (gap)
            out[used++] = '\n';
        gap = 0;
        if (item) {
            memcpy(out + used, "\xe2\x80\xa2 ", 4);
            used += 4;
        }
        for (; p < stop; p++) {
            if (*p == '`' || (*p == '*' && p[1] == '*' && p++))
                continue;
            out[used++] = *p;
        }
        out[used++] = '\n';
    }
    while (used > 0 && out[used - 1] == '\n')
        used--;
    out[used] = '\0';
}
