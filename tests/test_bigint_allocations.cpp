/* GNU ld wrapped allocation calls; run only on the Linux memory-audit job. */
#include "bigint.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static size_t calls;
static size_t fail_at;
static int tracking;

#ifdef __cplusplus
extern "C"
{
#endif
    void *__real_malloc(size_t);
    void *__real_calloc(size_t, size_t);

    void *__wrap_malloc(size_t n)
    {
        if (tracking && ++calls == fail_at)
            return NULL;
        return __real_malloc(n);
    }

    void *__wrap_calloc(size_t n, size_t size)
    {
        if (tracking && ++calls == fail_at)
            return NULL;
        return __real_calloc(n, size);
    }
#ifdef __cplusplus
}
#endif

typedef int (*operation)(const BigInt *, const BigInt *, BigInt *);

static void check_allocations(operation op, const char *left, const char *right,
                              const char *expected, size_t count)
{
    /* Each fallible allocation must preserve the destination; test success too.
       Run with a separate destination and with both operand aliases. */
    for (int alias = 0; alias < 3; ++alias)
    {
        for (size_t failure = 0; failure <= count; ++failure)
        {
            BigInt a = {0}, b = {0}, out = {0};
            assert(bigint_init(&a, left));
            assert(bigint_init(&b, right));
            assert(bigint_init(&out, "777"));
            BigInt *dest = alias == 1 ? &a : (alias == 2 ? &b : &out);
            const char *original = alias == 1 ? left : (alias == 2 ? right : "777");
            calls = 0;
            fail_at = failure;
            tracking = 1;
            int ok = op(&a, &b, dest);
            tracking = 0;
            if (failure)
            {
                assert(!ok);
                assert(calls == failure);
                assert(strcmp(dest->digits, original) == 0);
            }
            else
            {
                assert(ok);
                assert(calls == count);
                assert(strcmp(dest->digits, expected) == 0);
            }
            if (alias != 1)
                assert(strcmp(a.digits, left) == 0);
            if (alias != 2)
                assert(strcmp(b.digits, right) == 0);
            bigint_free(&a);
            bigint_free(&b);
            bigint_free(&out);
        }
    }
}

int main(void)
{
    check_allocations(bigint_add, "999", "1", "1000", 1);
    check_allocations(bigint_add, "10", "20", "30", 1);
    check_allocations(bigint_subtract, "999", "1", "998", 1);
    check_allocations(bigint_subtract, "100000000000000000000", "99999999999999999999", "1", 2);
    check_allocations(bigint_multiply, "999", "999", "998001", 1);
    check_allocations(bigint_multiply, "12", "2", "24", 1);
    check_allocations(bigint_multiply, "123", "0", "0", 1);
    puts("PASS: allocation counts and transactional failure paths (45 scenarios)");
    return 0;
}
