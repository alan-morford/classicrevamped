// Which release the update check offers, and its notes. Runs on the build
// machine: make test. With a file, says what it would offer from it.
#include "../src/release.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failed;
#define CHECK(c) do { if (!(c)) { printf("line %d: %s\n", __LINE__, #c); failed = 1; } } while (0)

#define IPK(v) "\"assets\":[{\"name\":\"src.zip\",\"browser_download_url\":\"https://h/s.zip\"}," \
               "{\"name\":\"c_" v ".IPK\",\"browser_download_url\":\"https:\\/\\/h\\/" v ".ipk\"}]"

int main(int argc, char **argv)
{
    static struct release r;
    static char t[16384];
    if (argc > 2) {
        static char json[1 << 20];
        FILE *f = fopen(argv[1], "r");
        if (!f || !fread(json, 1, sizeof(json) - 1, f))
            return 1;
        if (!release_pick(json, argv[2], &r))
            return puts("nothing newer"), 0;
        release_text(r.notes, t, sizeof(t));
        printf("%s\n%s\n%s\n", r.version, r.url, t);
        return 0;
    }
    CHECK(release_newer("v1.10.0", "1.9.9") && !release_newer("1.9.9", "v1.10.0"));
    CHECK(!release_newer("1.1", "1.1.0") && !release_newer("1.1.0", "1.1"));
    CHECK(release_newer("1.1.0.1", "1.1.0") && release_newer("2", "1.9"));
    CHECK(!release_newer("1.1.0-beta", "1.1.0"));

    // out of order, a draft, one without an .ipk, a pre-release
    static const char list[] =
        " [ {\"tag_name\":\"v1.2.0\",\"draft\":false,\"body\":\"old\"," IPK("1.2.0") "},"
        "{\"tag_name\":\"v9.0.0\",\"draft\":true," IPK("9.0.0") "},"
        "{\"tag_name\":\"v8.0.0\",\"draft\":false,\"assets\":[]},"
        "{\"tag_name\":\"nightly\"," IPK("7") "},"
        "{\"author\":{\"tag_name\":\"v99\",\"x\":[1,{\"y\":null}]},\"tag_name\":\"v1.3.0\","
        "\"prerelease\":true,\"draft\":false,\"body\":\"a \\\"b\\\" \\u2019\\ud83d\\ude00\"," IPK("1.3.0") "},"
        "{\"tag_name\":\"v1.1.9\"," IPK("1.1.9") "} ] ";
    CHECK(release_pick(list, "1.1.0", &r) == 1);
    CHECK(strcmp(r.version, "1.3.0") == 0 && strcmp(r.url, "https://h/1.3.0.ipk") == 0);
    CHECK(strcmp(r.notes, "a \"b\" \xe2\x80\x99\xf0\x9f\x98\x80") == 0);
    CHECK(release_pick(list, "1.3.0", &r) == 0);
    CHECK(release_pick("[]", "1.0", &r) == 0 && release_pick("", "1.0", &r) == 0);
    CHECK(release_pick("{\"message\":\"API rate limit exceeded\"}", "1.0", &r) == 0);
    // cut short anywhere, it is not read past its end
    for (size_t n = 0; n < sizeof(list) - 1; n++) {
        char *cut = malloc(n + 1);
        memcpy(cut, list, n);
        cut[n] = '\0';
        release_pick(cut, "1.0", &r);
        free(cut);
    }

    release_text("Hi\r\n\r\n## What's New in 1.2\r\n\r\n- **Fast:** it is `quick`\r\n* two\r\n\r\n\r\nmore\r\n\r\n"
                 "### Fixes\r\n- no\r\n", t, sizeof(t));
    CHECK(strcmp(t, "\xe2\x80\xa2 Fast: it is quick\n\xe2\x80\xa2 two\n\nmore") == 0);
    release_text("### New\n- a\n\n**Fixes**\n- b", t, sizeof(t));
    CHECK(strcmp(t, "New\n\xe2\x80\xa2 a\n\nFixes\n\xe2\x80\xa2 b") == 0);
    release_text("", t, sizeof(t));
    CHECK(t[0] == '\0');
    static char small[40];
    release_text("- one line that is long\n- another line that is long", small, sizeof(small));
    CHECK(strlen(small) < sizeof(small));
    puts(failed ? "FAIL" : "ok");
    return failed;
}
