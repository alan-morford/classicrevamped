// The update check's plain part: which of GitHub's releases to offer, and its
// notes as text. No SDL and no network, so the build machine can test it.
#ifndef CLASSIC_RELEASE_H
#define CLASSIC_RELEASE_H

#include <stddef.h>

struct release {
    char version[32];
    char url[512];              // the .ipk's
    char notes[16384];          // as GitHub has them: markdown
};

// Is version a newer than b? "v1.10" is newer than "1.9.2".
int release_newer(const char *a, const char *b);

// The newest release in GitHub's list (JSON) that has an .ipk and is newer
// than local. Pre-releases count, drafts don't. Returns 1 when there is one.
int release_pick(const char *json, const char *local, struct release *out);

// The "What's new" section of the notes, or all of them when they have none,
// as plain lines: no marks, and bullets for list items.
void release_text(const char *notes, char *out, size_t cap);

#endif
