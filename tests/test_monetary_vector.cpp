#include "monetary_vector.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

int main(void)
{
#ifdef __cplusplus
    BigIntArray denominations{}, counts{}, empty{};
#else
    BigIntArray denominations = {0}, counts = {0}, empty = {0};
#endif
    BigInt result = {NULL};
    assert(bigint_array_create(&denominations, 3));
    assert(bigint_array_create(&counts, 3));
    assert(bigint_init(&denominations.items[0], "500"));
    assert(bigint_init(&denominations.items[1], "25"));
    assert(bigint_init(&denominations.items[2], "1"));
    assert(bigint_init(&counts.items[0], "100000000000000000000000000000000000000000000000000"));
    assert(bigint_init(&counts.items[1], "3"));
    assert(bigint_init(&counts.items[2], "2"));
    assert(monetary_value(&denominations, &counts, &result));
    assert(strcmp(result.digits, "50000000000000000000000000000000000000000000000000077") == 0);
    assert(monetary_piece_count(&counts, &result));
    assert(strcmp(result.digits, "100000000000000000000000000000000000000000000000005") == 0);
    assert(bigint_init(&result, "987"));
    assert(!monetary_value(NULL, &counts, &result));
    assert(!monetary_value(&empty, &empty, &result));
    assert(!monetary_value(&denominations, &empty, &result));
    assert(!monetary_piece_count(&empty, &result));
    assert(strcmp(result.digits, "987") == 0);

    assert(bigint_init(&denominations.items[1], "0"));
    assert(bigint_init(&counts.items[1], "0"));
    assert(!monetary_value(&denominations, &counts, &result));
    assert(strcmp(result.digits, "987") == 0);
    assert(bigint_init(&denominations.items[1], "25"));
    bigint_free(&counts.items[2]);
    assert(!monetary_value(&denominations, &counts, &result));
    assert(!monetary_piece_count(&counts, &result));
    assert(strcmp(result.digits, "987") == 0);
    assert(bigint_init(&counts.items[2], "0"));
    assert(bigint_init(&counts.items[0], "0"));
    assert(monetary_value(&denominations, &counts, &result));
    assert(strcmp(result.digits, "0") == 0);
    assert(monetary_piece_count(&counts, &result));
    assert(strcmp(result.digits, "0") == 0);

    /* Destination aliasing must not alter any operand until evaluation ends. */
    assert(bigint_init(&counts.items[0], "2"));
    assert(bigint_init(&counts.items[1], "3"));
    assert(monetary_value(&denominations, &counts, &counts.items[0]));
    assert(strcmp(counts.items[0].digits, "1075") == 0);
    assert(monetary_piece_count(&counts, &counts.items[0]));
    assert(strcmp(counts.items[0].digits, "1078") == 0);

    bigint_free(&result);
    bigint_array_free(&denominations);
    bigint_array_free(&counts);
    puts("PASS: shared monetary vector contract");
    return 0;
}
