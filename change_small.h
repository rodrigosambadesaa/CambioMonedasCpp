#ifndef PROGVORAZ_CHANGE_SMALL_H
#define PROGVORAZ_CHANGE_SMALL_H

#include "bigint.h"
#include <limits.h>
#include <stdint.h>
#include <stdio.h>

/* DP sizes are bounded machine integers, not arbitrary-precision amounts.
 * Validate the entire canonical decimal before publishing a clipped value.
 */
static inline int change_to_size(const BigInt *n, size_t limit, size_t *out, int saturate)
{
    if (!n || !n->digits || !out || !*n->digits ||
        (n->digits[0] == '0' && n->digits[1]))
        return 0;

    size_t value = 0;
    for (const char *p = n->digits; *p; ++p)
    {
        if (*p < '0' || *p > '9')
            return 0;
        size_t digit = (size_t)(*p - '0');
        if (value > limit / 10 || (value == limit / 10 && digit > limit % 10))
        {
            if (!saturate)
                return 0;
            value = limit;
        }
        else
            value = value * 10 + digit;
    }
    *out = value;
    return 1;
}

static inline int change_from_size(size_t value, BigInt *out)
{
    char text[sizeof(size_t) * CHAR_BIT + 1];
    return out && snprintf(text, sizeof(text), "%zu", value) > 0 && bigint_init(out, text);
}

#ifdef __cplusplus
#define CHANGE_EMPTY_ARRAY {}
#else
#define CHANGE_EMPTY_ARRAY {0}
#endif

/* Preserve the previous result if any allocation fails. */
static inline int change_publish_sizes(const size_t *counts, size_t len, BigIntArray *out)
{
    BigIntArray replacement = CHANGE_EMPTY_ARRAY;
    if (!counts || !out || !bigint_array_create(&replacement, len))
        return 0;
    for (size_t i = 0; i < len; ++i)
    {
        BigInt value = {NULL};
        int ok = change_from_size(counts[i], &value) && bigint_array_set(&replacement, i, &value);
        bigint_free(&value);
        if (!ok)
        {
            bigint_array_free(&replacement);
            return 0;
        }
    }
    bigint_array_free(out);
    *out = replacement;
    return 1;
}

static inline int change_valid_inputs(const BigInt *amount, const BigIntArray *denom,
                                      const BigIntArray *stock)
{
    size_t ignored;
    if (!change_to_size(amount, 0, &ignored, 1) || !denom || !denom->items || !denom->len ||
        (stock && (!stock->items || stock->len != denom->len)))
        return 0;
    for (size_t i = 0; i < denom->len; ++i)
    {
        if (!change_to_size(&denom->items[i], 0, &ignored, 1) ||
            bigint_is_zero(&denom->items[i]) ||
            (stock && !change_to_size(&stock->items[i], 0, &ignored, 1)))
            return 0;
    }
    return 1;
}

/* Closed form: exact or nearest with one denomination, no DP allocation. */
static inline int change_single_denomination(const BigInt *amount, const BigIntArray *denom,
                                              const BigIntArray *stock, size_t minimum,
                                              size_t maximum, int nearest, BigInt *covered,
                                              BigIntArray *result)
{
    if (!result || (nearest && !covered) || minimum > maximum || !denom || denom->len != 1 ||
        !change_valid_inputs(amount, denom, stock))
        return 0;

    BigInt count = {NULL}, remainder = {NULL}, lower = {NULL}, upper = {NULL}, paid = {NULL};
    BigIntArray replacement = CHANGE_EMPTY_ARRAY;
    int ok = bigint_divmod(amount, &denom->items[0], &count, &remainder);
    if (ok && stock && bigint_compare(&count, &stock->items[0]) > 0)
        ok = bigint_set(&count, &stock->items[0]);
    if (ok && maximum != SIZE_MAX)
    {
        ok = change_from_size(maximum, &upper);
        if (ok && bigint_compare(&count, &upper) > 0)
            ok = bigint_set(&count, &upper);
    }
    if (ok)
        ok = change_from_size(minimum, &lower) && bigint_compare(&count, &lower) >= 0 &&
             (!nearest || !bigint_is_zero(&count)) &&
             bigint_multiply(&count, &denom->items[0], &paid) &&
             (nearest || bigint_compare(&paid, amount) == 0) &&
             bigint_array_create(&replacement, 1) && bigint_array_set(&replacement, 0, &count);
    if (ok && covered)
        ok = bigint_set(covered, &paid);
    if (ok)
    {
        bigint_array_free(result);
        *result = replacement;
    }
    else
        bigint_array_free(&replacement);
    bigint_free(&count);
    bigint_free(&remainder);
    bigint_free(&lower);
    bigint_free(&upper);
    bigint_free(&paid);
    return ok;
}

/* At most one/two pieces: O(n)/O(n²), independent of amount magnitude.
 * Ties prefer fewer pieces, then the original denomination order.
 * Callers limit the quadratic path to 256 denominations.
 */
static inline int change_short_plan(const BigInt *amount, const BigIntArray *denom,
                                    const BigIntArray *stock, size_t minimum, size_t maximum,
                                    int nearest, BigInt *covered, BigIntArray *result)
{
    if (!result || (nearest && !covered) || minimum > maximum ||
        (maximum != 1 && maximum != 2) || !change_valid_inputs(amount, denom, stock) ||
        (maximum == 2 && denom->len > 256))
        return 0;

    BigInt one = {NULL}, two = {NULL}, best = {NULL};
    BigIntArray replacement = CHANGE_EMPTY_ARRAY;
    size_t first = denom->len, second = denom->len;
    int ok = bigint_init(&one, "1") && bigint_init(&two, "2") && bigint_init(&best, "0");
    if (ok && minimum <= 1)
    {
        for (size_t i = 0; i < denom->len && ok; ++i)
        {
            if ((!stock || bigint_compare(&stock->items[i], &one) >= 0) &&
                bigint_compare(&denom->items[i], amount) <= 0 &&
                bigint_compare(&denom->items[i], &best) > 0)
            {
                ok = bigint_set(&best, &denom->items[i]);
                first = i;
            }
        }
    }
    if (ok && maximum == 2)
    {
        for (size_t i = 0; i < denom->len && ok; ++i)
        {
            if (stock && bigint_compare(&stock->items[i], &one) < 0)
                continue;
            for (size_t j = i; j < denom->len && ok; ++j)
            {
                if (stock && bigint_compare(&stock->items[j], i == j ? &two : &one) < 0)
                    continue;
                BigInt sum = {NULL};
                ok = bigint_add(&denom->items[i], &denom->items[j], &sum);
                if (ok && bigint_compare(&sum, amount) <= 0 && bigint_compare(&sum, &best) > 0)
                {
                    ok = bigint_set(&best, &sum);
                    first = i;
                    second = j;
                }
                bigint_free(&sum);
            }
        }
    }
    ok = ok && (first != denom->len || (!nearest && !minimum && bigint_is_zero(amount))) &&
         (nearest || bigint_compare(&best, amount) == 0) &&
         bigint_array_create(&replacement, denom->len);
    if (ok && first != denom->len)
        ok = bigint_array_set(&replacement, first, first == second ? &two : &one);
    if (ok && second != denom->len && first != second)
        ok = bigint_array_set(&replacement, second, &one);
    if (ok && covered)
        ok = bigint_set(covered, &best);
    if (ok)
    {
        bigint_array_free(result);
        *result = replacement;
    }
    else
        bigint_array_free(&replacement);
    bigint_free(&one);
    bigint_free(&two);
    bigint_free(&best);
    return ok;
}

#undef CHANGE_EMPTY_ARRAY
#endif
