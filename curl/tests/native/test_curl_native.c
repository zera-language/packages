#include "../../src/curl_internal.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_pass = 0;

#define CHECK(cond)                                                       \
    do {                                                                  \
        if (!(cond)) {                                                    \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
            exit(1);                                                      \
        }                                                                 \
        g_pass++;                                                         \
    } while (0)

static void test_curl_buf_growth_and_nul(void) {
    CurlBuf b = {0};
    CHECK(b.data == NULL && b.len == 0 && b.cap == 0 && !b.overflow);

    const char* chunk = "hello-";
    CHECK(curl_buf_append(&b, chunk, 6));
    CHECK(b.len == 6 && strcmp(b.data, "hello-") == 0);

    char big[512];
    memset(big, 'x', sizeof(big));
    CHECK(curl_buf_append(&b, big, sizeof(big)));
    CHECK(b.len == 6 + sizeof(big));
    CHECK(b.data[b.len] == '\0');
    CHECK(b.cap >= b.len + 1);

    /* Zero-length append preserves contents without error */
    CHECK(curl_buf_append(&b, "abc", 0));
    CHECK(!b.overflow);
    CHECK(b.len == 6 + sizeof(big));

    curl_buf_free(&b);
    CHECK(b.data == NULL && b.len == 0 && b.cap == 0);
}

static void test_curl_buf_max_bytes_guard(void) {
    CurlBuf b = {0};
    b.maxBytes = 10;

    CHECK(curl_buf_append(&b, "123456", 6));
    CHECK(!b.overflow);
    CHECK(curl_buf_append(&b, "7890", 4));
    CHECK(b.len == 10 && strcmp(b.data, "1234567890") == 0);

    /* Exceeding maxBytes sets overflow and preserves buffer size */
    CHECK(!curl_buf_append(&b, "!", 1));
    CHECK(b.overflow);
    CHECK(b.len == 10);

    /* NULL pointer guard */
    CHECK(!curl_buf_append(NULL, "a", 1));

    curl_buf_free(&b);
}

static void test_header_line_classifier(void) {
    const char* k = NULL;
    size_t klen = 0;
    const char* v = NULL;
    size_t vlen = 0;

    /* HTTP status lines (redirect / final status boundaries) */
    CHECK(curl_classify_header_line("HTTP/1.1 302 Found\r\n", 20, &k, &klen, &v, &vlen) == CURL_HDR_STATUS_RESET);
    CHECK(curl_classify_header_line("HTTP/2 200\n", 11, &k, &klen, &v, &vlen) == CURL_HDR_STATUS_RESET);

    /* Regular header with surrounding spaces and CRLF */
    const char* line = "  Content-Type :   application/json; charset=utf-8  \r\n";
    CHECK(curl_classify_header_line(line, strlen(line), &k, &klen, &v, &vlen) == CURL_HDR_FIELD);
    CHECK(klen == strlen("Content-Type") && strncmp(k, "Content-Type", klen) == 0);
    CHECK(vlen == strlen("application/json; charset=utf-8") &&
          strncmp(v, "application/json; charset=utf-8", vlen) == 0);

    /* Standard header without extra spaces */
    const char* std_line = "X-Request-Id:   req_42\r\n";
    CHECK(curl_classify_header_line(std_line, strlen(std_line), &k, &klen, &v, &vlen) == CURL_HDR_FIELD);
    CHECK(klen == strlen("X-Request-Id") && strncmp(k, "X-Request-Id", klen) == 0);
    CHECK(vlen == strlen("req_42") && strncmp(v, "req_42", vlen) == 0);

    /* Empty value header */
    const char* empty_val = "X-Empty:   \r\n";
    CHECK(curl_classify_header_line(empty_val, strlen(empty_val), &k, &klen, &v, &vlen) == CURL_HDR_FIELD);
    CHECK(klen == 7 && vlen == 0);

    /* Ignored / malformed lines */
    CHECK(curl_classify_header_line(NULL, 0, &k, &klen, &v, &vlen) == CURL_HDR_SKIP);
    CHECK(curl_classify_header_line("\r\n", 2, &k, &klen, &v, &vlen) == CURL_HDR_SKIP);
    CHECK(curl_classify_header_line("no-colon-here\r\n", 15, &k, &klen, &v, &vlen) == CURL_HDR_SKIP);
    CHECK(curl_classify_header_line(": missing-key\r\n", 15, &k, &klen, &v, &vlen) == CURL_HDR_SKIP);
}

int main(void) {
    test_curl_buf_growth_and_nul();
    test_curl_buf_max_bytes_guard();
    test_header_line_classifier();
    printf("[curl native] %d checks passed.\n", g_pass);
    return 0;
}
