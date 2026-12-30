#ifndef ZERA_CURL_INTERNAL_H
#define ZERA_CURL_INTERNAL_H

#include <ctype.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    char*  data;
    size_t len;
    size_t cap;
    size_t maxBytes;
    bool   overflow;
} CurlBuf;

static inline void curl_buf_free(CurlBuf* b) {
    if (!b) return;
    free(b->data);
    b->data = NULL;
    b->len = 0;
    b->cap = 0;
}

static inline bool curl_buf_append(CurlBuf* b, const char* ptr, size_t n) {
    if (!b) return false;
    if (b->maxBytes > 0 && b->len + n > b->maxBytes) {
        b->overflow = true;
        return false;
    }
    if (b->len + n + 1 > b->cap) {
        size_t newCap = b->cap == 0 ? 4096 : b->cap * 2;
        while (newCap < b->len + n + 1) newCap *= 2;
        char* nb = (char*)realloc(b->data, newCap);
        if (!nb) return false;
        b->data = nb;
        b->cap = newCap;
    }
    if (n > 0 && ptr != NULL) memcpy(b->data + b->len, ptr, n);
    b->len += n;
    b->data[b->len] = '\0';
    return true;
}

typedef enum {
    CURL_HDR_SKIP = 0,
    CURL_HDR_STATUS_RESET,
    CURL_HDR_FIELD
} CurlHeaderLineKind;

// Parses one raw HTTP header line into lowercase trimmed key + trimmed value spans.
static inline CurlHeaderLineKind curl_classify_header_line(
    const char* line, size_t len,
    const char** outKey, size_t* outKeyLen,
    const char** outVal, size_t* outValLen) {
    if (!line || len == 0) return CURL_HDR_SKIP;
    if (len >= 5 && strncmp(line, "HTTP/", 5) == 0) {
        return CURL_HDR_STATUS_RESET;
    }
    const char* colon = (const char*)memchr(line, ':', len);
    if (!colon) return CURL_HDR_SKIP;

    size_t kstart = 0;
    while (kstart < (size_t)(colon - line) && (line[kstart] == ' ' || line[kstart] == '\t')) kstart++;
    size_t klen = (size_t)(colon - line) - kstart;
    while (klen > 0 && (line[kstart + klen - 1] == ' ' || line[kstart + klen - 1] == '\t')) klen--;
    if (klen == 0) return CURL_HDR_SKIP;

    size_t vstart = (size_t)(colon - line) + 1;
    while (vstart < len && (line[vstart] == ' ' || line[vstart] == '\t')) vstart++;
    size_t vend = len;
    while (vend > vstart && (line[vend - 1] == ' ' || line[vend - 1] == '\t' ||
                             line[vend - 1] == '\r' || line[vend - 1] == '\n')) vend--;

    if (outKey) *outKey = line + kstart;
    if (outKeyLen) *outKeyLen = klen;
    if (outVal) *outVal = line + vstart;
    if (outValLen) *outValLen = vend - vstart;
    return CURL_HDR_FIELD;
}

#endif // ZERA_CURL_INTERNAL_H
