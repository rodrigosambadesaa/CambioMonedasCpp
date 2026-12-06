#ifndef PROGVORAZ_MONETARY_VECTOR_H
#define PROGVORAZ_MONETARY_VECTOR_H

#include "bigint.h"

/* Sum exact nonnegative quantities; leave the destination unchanged on error. */
static inline int monetary_piece_count(const BigIntArray *counts, BigInt *total)
{
    if (!counts || !counts->items || !counts->len || !total)
        return 0;

    BigInt sum = {NULL};
    if (!bigint_init(&sum, "0"))
        return 0;
    for (size_t i = 0; i < counts->len; ++i)
    {
        if (!bigint_add(&sum, &counts->items[i], &sum))
        {
            bigint_free(&sum);
            return 0;
        }
    }
    bigint_free(total);
    *total = sum;
    return 1;
}

/* Exact dot product of positive denominations and nonnegative counts.
 * Validate every operand even when its corresponding count is zero.
 * Publish only after the entire vector has been validated and evaluated.
 */
static inline int monetary_value(const BigIntArray *denominations, const BigIntArray *counts,
                                 BigInt *total)
{
    if (!denominations || !counts || !total || !denominations->items || !counts->items ||
        !denominations->len || denominations->len != counts->len)
        return 0;

    BigInt sum = {NULL};
    if (!bigint_init(&sum, "0"))
        return 0;
    for (size_t i = 0; i < counts->len; ++i)
    {
        BigInt product = {NULL};
        int ok = !bigint_is_zero(&denominations->items[i]) &&
                 bigint_multiply(&denominations->items[i], &counts->items[i], &product) &&
                 bigint_add(&sum, &product, &sum);
        bigint_free(&product);
        if (!ok)
        {
            bigint_free(&sum);
            return 0;
        }
    }
    bigint_free(total);
    *total = sum;
    return 1;
}

#endif
