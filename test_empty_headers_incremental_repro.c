/*
 * Standalone regression test for incremental phr_parse_headers() on empty
 * header / trailer blocks ("\r\n" or "\n") when last_len != 0.
 *
 * When a caller uses phr_parse_headers() in the documented incremental read
 * loop (passing last_len = prev_len, e.g. parsing chunked trailers with
 * consume_trailer = 0), receiving "\r" followed by "\n" invokes is_complete(),
 * which requires two consecutive line breaks (ret_cnt == 2). An empty header
 * section terminates after a single line break, causing phr_parse_headers() to
 * stall forever returning -2, or scan into subsequent body bytes and return -1.
 */
#include <stdio.h>
#include <string.h>
#include "picohttpparser.h"

static int check_int(const char *name, int got, int want)
{
    if (got != want) {
        fprintf(stderr, "FAIL %s: got %d, want %d\n", name, got, want);
        return 1;
    }
    return 0;
}

int main(void)
{
    int failures = 0;
    struct phr_header headers[4];
    size_t num_headers;
    int ret;

    /* 1. Empty CRLF header block arriving 1 byte at a time: "\r" then "\n" */
    {
        const char *buf = "\r\n";
        num_headers = 4;
        ret = phr_parse_headers(buf, 1, headers, &num_headers, 0);
        failures += check_int("empty crlf step 1 (len=1, last_len=0)", ret, -2);

        num_headers = 4;
        ret = phr_parse_headers(buf, 2, headers, &num_headers, 1);
        failures += check_int("empty crlf step 2 (len=2, last_len=1)", ret, 2);
        failures += check_int("empty crlf num_headers", (int)num_headers, 0);
    }

    /* 2. Empty CRLF header block followed by body bytes: "\r" then "\nBODY12345" */
    {
        const char *buf = "\r\nBODY12345";
        num_headers = 4;
        ret = phr_parse_headers(buf, 1, headers, &num_headers, 0);
        failures += check_int("empty crlf + body step 1", ret, -2);

        num_headers = 4;
        ret = phr_parse_headers(buf, strlen(buf), headers, &num_headers, 1);
        failures += check_int("empty crlf + body step 2", ret, 2);
        failures += check_int("empty crlf + body num_headers", (int)num_headers, 0);
    }

    /* 3. Empty CRLF header block followed by binary body containing bare CR: "\r\n\rX\n" */
    {
        const char *buf = "\r\n\rX\n";
        num_headers = 4;
        ret = phr_parse_headers(buf, 1, headers, &num_headers, 0);
        failures += check_int("empty crlf + bare-cr body step 1", ret, -2);

        num_headers = 4;
        ret = phr_parse_headers(buf, strlen(buf), headers, &num_headers, 1);
        failures += check_int("empty crlf + bare-cr body step 2", ret, 2);
        failures += check_int("empty crlf + bare-cr body num_headers", (int)num_headers, 0);
    }

    /* 4. Chunked decoder (consume_trailer = 0) followed by fragmented empty trailer */
    {
        struct phr_chunked_decoder dec = {0};
        char wire[] = "5\r\nhello\r\n0\r\n\r";
        size_t bufsz = sizeof(wire) - 1;
        ssize_t cret = phr_decode_chunked(&dec, wire, &bufsz);
        failures += check_int("chunked decode leftover", (int)cret, 1);
        failures += check_int("chunked decode payload len", (int)bufsz, 5);

        char trailer[8];
        trailer[0] = wire[bufsz]; /* '\r' */
        num_headers = 4;
        ret = phr_parse_headers(trailer, 1, headers, &num_headers, 0);
        failures += check_int("chunked empty trailer step 1", ret, -2);

        trailer[1] = '\n';
        num_headers = 4;
        ret = phr_parse_headers(trailer, 2, headers, &num_headers, 1);
        failures += check_int("chunked empty trailer step 2", ret, 2);
        failures += check_int("chunked empty trailer num_headers", (int)num_headers, 0);
    }

    /* 5. Sanity checks: invalid bare CR at start still errors; non-empty headers still work */
    {
        const char *bad = "\rX";
        num_headers = 4;
        ret = phr_parse_headers(bad, 2, headers, &num_headers, 1);
        failures += check_int("bare cr error with last_len=1", ret, -1);

        const char *good = "Host: example.com\r\n\r\n";
        size_t glen = strlen(good);
        size_t prev = 0;
        ret = -2;
        for (size_t i = 1; i <= glen; i++) {
            num_headers = 4;
            ret = phr_parse_headers(good, i, headers, &num_headers, prev);
            if (ret != -2)
                break;
            prev = i;
        }
        failures += check_int("non-empty incremental headers ret", ret, (int)glen);
        failures += check_int("non-empty incremental headers count", (int)num_headers, 1);
    }

    if (failures != 0) {
        fprintf(stderr, "TOTAL FAILURES: %d\n", failures);
        return 1;
    }
    printf("PASS: all incremental phr_parse_headers empty-block checks succeeded\n");
    return 0;
}
