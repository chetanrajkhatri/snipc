#include "../src/store.h"
#include "../src/util.h"

#include <stdio.h>
#include <string.h>

static int g_failures = 0;

#define TEST_ASSERT(cond)                                                     \
    do {                                                                      \
        if (!(cond)) {                                                        \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);   \
            g_failures++;                                                     \
        }                                                                     \
    } while (0)

static void test_url_and_slug_validation(void) {
    TEST_ASSERT(is_valid_url("https://example.com"));
    TEST_ASSERT(is_valid_url("http://localhost:8080/docs?a=1"));
    TEST_ASSERT(!is_valid_url("javascript:alert(1)"));
    TEST_ASSERT(!is_valid_url("ftp://example.com"));
    TEST_ASSERT(!is_valid_url("https://"));
    TEST_ASSERT(!is_valid_url("https://example.com/bad\npath"));

    TEST_ASSERT(is_valid_slug("docs"));
    TEST_ASSERT(is_valid_slug("my_link-01"));
    TEST_ASSERT(!is_valid_slug("a"));
    TEST_ASSERT(!is_valid_slug("api"));
    TEST_ASSERT(!is_valid_slug("health"));
    TEST_ASSERT(!is_valid_slug("bad/slug"));

    TEST_ASSERT(is_valid_host("localhost:8080"));
    TEST_ASSERT(is_valid_host("snipc.example.com"));
    TEST_ASSERT(!is_valid_host("bad host"));
    TEST_ASSERT(!is_valid_host(""));
}

static void test_parsing_and_escaping(void) {
    char buf[128];

    TEST_ASSERT(json_get_string("{\"url\":\"https://a.com/x\",\"slug\":\"go\"}",
                                "url", buf, sizeof(buf)));
    TEST_ASSERT(strcmp(buf, "https://a.com/x") == 0);

    long num = 0;
    TEST_ASSERT(json_get_long("{\"max_clicks\":42,\"paused\":true}", "max_clicks", &num));
    TEST_ASSERT(num == 42);
    TEST_ASSERT(json_get_long("{\"paused\":true}", "paused", &num));
    TEST_ASSERT(num == 1);
    TEST_ASSERT(json_get_long("{\"paused\":false}", "paused", &num));
    TEST_ASSERT(num == 0);

    /* Escaped key/value patterns inside string values must not spoof top-level keys. */
    TEST_ASSERT(!json_get_long("{\"title\":\"check \\\"paused\\\":true\",\"url\":\"https://a.com\"}",
                               "paused", &num));
    TEST_ASSERT(!json_get_string("{\"title\":\"x \\\"slug\\\":\\\"evil\\\"\",\"url\":\"https://a.com\"}",
                                 "slug", buf, sizeof(buf)));
    TEST_ASSERT(json_get_string("{\"title\":\"x \\\"slug\\\":\\\"evil\\\"\",\"slug\":\"good\"}",
                                "slug", buf, sizeof(buf)));
    TEST_ASSERT(strcmp(buf, "good") == 0);

    TEST_ASSERT(form_get_value("url=https%3A%2F%2Fa.com%2Fhi+there&slug=hi",
                               "url", buf, sizeof(buf)));
    TEST_ASSERT(strcmp(buf, "https://a.com/hi there") == 0);

    TEST_ASSERT(json_escape(buf, sizeof(buf), "a\"b\\c\n") > 0);
    TEST_ASSERT(strcmp(buf, "a\\\"b\\\\c\\n") == 0);

    TEST_ASSERT(csv_escape(buf, sizeof(buf), "hi \"snipc\"") > 0);
    TEST_ASSERT(strcmp(buf, "\"hi \"\"snipc\"\"\"") == 0);

    TEST_ASSERT(is_valid_iso_time(""));
    TEST_ASSERT(is_valid_iso_time("2027-01-02T12:30:00Z"));
    TEST_ASSERT(!is_valid_iso_time("not-a-timestamp"));
}

static void test_store_lifecycle(void) {
    const char *db_path = "test_snipc_links.db";
    remove(db_path);

    LinkStore store;
    TEST_ASSERT(store_init(&store, db_path) == 0);
    TEST_ASSERT(store.count == 0);

    LinkCreateInput in;
    memset(&in, 0, sizeof(in));
    in.target_url = "https://www.kernel.org";
    in.custom_slug = "linux";
    in.title = "Linux\tKernel\n";
    in.tag = "Docs";
    in.expires_at = "2099-01-01T00:00:00Z";
    in.max_clicks = 2;

    LinkRecord *rec = NULL;
    TEST_ASSERT(store_add(&store, &in, &rec) == 0);
    TEST_ASSERT(rec != NULL);
    TEST_ASSERT(strcmp(rec->title, "Linux Kernel") == 0);

    /* Duplicate custom slug (case-insensitive) must conflict. */
    in.custom_slug = "LINUX";
    TEST_ASSERT(store_add(&store, &in, NULL) == -1);

    /* Invalid expiration timestamp must return -3. */
    in.custom_slug = "badexp";
    in.expires_at = "invalid-date";
    TEST_ASSERT(store_add(&store, &in, NULL) == -3);

    /* Click cap & expiration check. */
    TEST_ASSERT(!store_is_expired(rec));
    TEST_ASSERT(store_record_click(&store, rec) == 0);
    TEST_ASSERT(!store_is_expired(rec));
    TEST_ASSERT(store_record_click(&store, rec) == 0);
    TEST_ASSERT(store_is_expired(rec));

    /* Update & reload persistence check. */
    TEST_ASSERT(store_update(&store, rec, NULL, "Updated", NULL, "", 1, 10, 1, 1) == 0);
    store_free(&store);

    LinkStore reloaded;
    TEST_ASSERT(store_init(&reloaded, db_path) == 0);
    TEST_ASSERT(reloaded.count == 1);
    LinkRecord *found = store_find(&reloaded, "linux");
    TEST_ASSERT(found != NULL);
    TEST_ASSERT(strcmp(found->title, "Updated") == 0);
    TEST_ASSERT(found->paused == 1);
    TEST_ASSERT(found->max_clicks == 10);
    TEST_ASSERT(found->clicks == 2);

    TEST_ASSERT(store_delete(&reloaded, "linux") == 1);
    TEST_ASSERT(reloaded.count == 0);
    store_free(&reloaded);
    remove(db_path);
}

int main(void) {
    test_url_and_slug_validation();
    test_parsing_and_escaping();
    test_store_lifecycle();

    if (g_failures > 0) {
        fprintf(stderr, "Tests failed: %d\n", g_failures);
        return 1;
    }
    printf("All SnipC unit tests passed.\n");
    return 0;
}
