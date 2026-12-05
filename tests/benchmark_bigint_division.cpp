/* Reproducible CPU-time benchmark; no timing assertion or CI threshold. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "bigint.h"

static int run_case(const char *label, const char *a_text, const char *b_text,
                    const char *expected_q, const char *expected_r, unsigned repetitions)
{
    BigInt a = {0}, b = {0}, q = {0}, r = {0};
    clock_t start, end;
    unsigned i;
    int ok = 0;
    if (!bigint_init(&a, a_text) || !bigint_init(&b, b_text))
        goto cleanup;
    /* Warm up and validate before measuring repeated destination replacement. */
    if (!bigint_divmod(&a, &b, &q, &r) ||
        strcmp(q.digits, expected_q) || strcmp(r.digits, expected_r))
        goto cleanup;
    start = clock();
    for (i = 0; i < repetitions; ++i)
    {
        if (!bigint_divmod(&a, &b, &q, &r) ||
            strcmp(q.digits, expected_q) || strcmp(r.digits, expected_r))
            goto cleanup;
    }
    end = clock();
    if (start == (clock_t)-1 || end == (clock_t)-1 || end < start)
        goto cleanup;
    printf("%s,%zu,%zu,%u,%.9f\n", label, strlen(a_text), strlen(b_text),
           repetitions, (double)(end - start) / CLOCKS_PER_SEC / repetitions);
    ok = 1;
cleanup:
    if (!ok)
        fprintf(stderr, "Failed benchmark case: %s\n", label);
    bigint_free(&a);
    bigint_free(&b);
    bigint_free(&q);
    bigint_free(&r);
    return ok;
}

/* For D=10^n-1: D*D+(D-1)=10^(2n)-10^n-1, with quotient D.
 * Construct the exact decimal strings independently of BigInt arithmetic. */
static int general_case(size_t n, unsigned repetitions)
{
    char a[4097], d[2049], r[2049];
    memset(a, '9', 2 * n);
    a[n - 1] = '8';
    a[2 * n] = '\0';
    memset(d, '9', n);
    d[n] = '\0';
    memcpy(r, d, n + 1);
    r[n - 1] = '8';
    return run_case("general", a, d, d, r, repetitions);
}

int main(void)
{
    char a[10001], q[10001];
    memset(a, '9', 10000);
    memset(q, '1', 10000);
    a[10000] = q[10000] = '\0';
    puts("case,dividend_digits,divisor_digits,repetitions,cpu_seconds_per_operation");
    if (!run_case("word", a, "9", q, "0", 1000) ||
        !general_case(128, 1000) ||
        !general_case(512, 100) ||
        !general_case(2048, 10))
        return EXIT_FAILURE;
    return EXIT_SUCCESS;
}
