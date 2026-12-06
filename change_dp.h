#ifndef PROGVORAZ_CHANGE_DP_H
#define PROGVORAZ_CHANGE_DP_H

#include "change_small.h"
#include <stdlib.h>
#include <string.h>

/* Each bounded row stores only the chosen quantity (four bytes per state).
 * A resource limit is distinct from a mathematical proof of infeasibility.
 */
#define CHANGE_DP_MAX_CHOICES ((size_t)32000000)
#define CHANGE_DP_MAX_AMOUNT ((size_t)500000)

/* Exact minimum-piece or nearest positive amount, with optional stock.
 * Return 1 on success, 0 if infeasible, -1 if unsupported/invalid/out of memory.
 * Ties prefer the first input denomination; bounded ties prefer fewer of the
 * current (later) denomination. Complexity O(amount * denomination count).
 */
static inline int change_dp_minimum(size_t amount, const size_t *values, const size_t *stock,
                                    size_t len, size_t maximum, int nearest, size_t *covered,
                                    size_t *counts)
{
    if (!len || !values || !covered || !counts || amount > CHANGE_DP_MAX_AMOUNT ||
        len > SIZE_MAX / sizeof(size_t))
        return -1;
    for (size_t i = 0; i < len; ++i)
        if (!values[i])
            return -1;
    const size_t stride = amount + 1;
    if (stock && len > CHANGE_DP_MAX_CHOICES / stride)
        return -1;

    const size_t inf = SIZE_MAX / 4;
    size_t *best = (size_t *)malloc(stride * sizeof(size_t));
    size_t *next = NULL, *queue = NULL, *coin = NULL;
    int64_t *scores = NULL;
    uint32_t *choice = NULL;
    int status = -1;
    size_t target = amount;
    if (!best)
        goto cleanup;
    for (size_t sum = 0; sum < stride; ++sum)
        best[sum] = inf;
    best[0] = 0;

    if (!stock)
    {
        coin = (size_t *)malloc(stride * sizeof(size_t));
        if (!coin)
            goto cleanup;
        for (size_t sum = 1; sum <= amount; ++sum)
        {
            coin[sum] = len;
            for (size_t i = 0; i < len; ++i)
            {
                size_t value = values[i];
                if (value <= sum && best[sum - value] != inf &&
                    best[sum - value] + 1 < best[sum])
                {
                    best[sum] = best[sum - value] + 1;
                    coin[sum] = i;
                }
            }
        }
    }
    else
    {
        next = (size_t *)malloc(stride * sizeof(size_t));
        queue = (size_t *)malloc(stride * sizeof(size_t));
        scores = (int64_t *)malloc(stride * sizeof(int64_t));
        choice = (uint32_t *)calloc(len * stride, sizeof(uint32_t));
        if (!next || !queue || !scores || !choice)
            goto cleanup;

        for (size_t i = 0; i < len; ++i)
        {
            size_t value = values[i], limit = stock[i];
            if (value > amount || !limit)
                continue;
            if (limit > amount / value)
                limit = amount / value;

            /* For sum = residue + m*value, minimize best[residue+k*value]
             * + m-k over m-limit <= k <= m. Maintain the minimum of best-k
             * in a monotone queue. Each position enters and leaves once.
             */
            for (size_t residue = 0; residue < value; ++residue)
            {
                size_t head = 0, tail = 0, m = 0;
                for (size_t sum = residue; sum <= amount; sum += value, ++m)
                {
                    if (best[sum] != inf)
                    {
                        int64_t score = (int64_t)best[sum] - (int64_t)m;
                        while (tail > head && scores[tail - 1] >= score)
                            --tail;
                        queue[tail] = m;
                        scores[tail++] = score;
                    }
                    while (tail > head && m - queue[head] > limit)
                        ++head;
                    next[sum] = inf;
                    if (tail > head)
                    {
                        next[sum] = (size_t)(scores[head] + (int64_t)m);
                        choice[i * stride + sum] = (uint32_t)(m - queue[head]);
                    }
                }
            }
            size_t *swap = best;
            best = next;
            next = swap;
        }
    }

    if (nearest)
        while (target && (best[target] == inf || best[target] > maximum))
            --target;
    if (best[target] == inf || best[target] > maximum || (nearest && !target))
    {
        status = 0;
        goto cleanup;
    }
    memset(counts, 0, len * sizeof(size_t));
    if (stock)
    {
        size_t remaining = target;
        for (size_t i = len; i > 0; --i)
        {
            size_t j = i - 1, used = choice[j * stride + remaining];
            if (used > stock[j] || used > remaining / values[j])
                goto cleanup;
            counts[j] = used;
            remaining -= used * values[j];
        }
        if (remaining)
            goto cleanup;
    }
    else
    {
        for (size_t remaining = target; remaining;)
        {
            size_t i = coin[remaining];
            if (i >= len || values[i] > remaining)
                goto cleanup;
            ++counts[i];
            remaining -= values[i];
        }
    }
    *covered = target;
    status = 1;

cleanup:
    free(best);
    free(next);
    free(queue);
    free(scores);
    free(coin);
    free(choice);
    return status;
}

/* BigInt boundary adapter. Publish only a fully reconstructed solution. */
static inline int change_dp_plan(const BigInt *amount, const BigIntArray *denom,
                                 const BigIntArray *stock, size_t amount_limit, size_t maximum,
                                 int nearest, BigInt *covered, BigIntArray *result)
{
    size_t target, paid = 0;
    if (!result || (nearest && !covered) ||
        !change_to_size(amount, amount_limit, &target, 0) || target > CHANGE_DP_MAX_AMOUNT)
        return -1;
    if (!change_valid_inputs(amount, denom, stock))
        return 0;
    if (denom->len > SIZE_MAX / sizeof(size_t))
        return -1;

    size_t *values = (size_t *)calloc(denom->len, sizeof(size_t));
    size_t *limits = stock ? (size_t *)calloc(denom->len, sizeof(size_t)) : NULL;
    size_t *counts = (size_t *)calloc(denom->len, sizeof(size_t));
    int status = -1;
    BigInt paid_big = {NULL};
    if (!values || !counts || (stock && !limits))
        goto cleanup;
    for (size_t i = 0; i < denom->len; ++i)
        if (!change_to_size(&denom->items[i], target + 1, &values[i], 1) ||
            (stock && !change_to_size(&stock->items[i], target, &limits[i], 1)))
            goto cleanup;
    status = change_dp_minimum(target, values, limits, denom->len, maximum, nearest, &paid, counts);
    if (status == 1)
    {
        if ((covered && !change_from_size(paid, &paid_big)) ||
            !change_publish_sizes(counts, denom->len, result))
            status = -1;
        else if (covered)
        {
            bigint_free(covered);
            *covered = paid_big;
            paid_big.digits = NULL;
        }
    }
cleanup:
    bigint_free(&paid_big);
    free(values);
    free(limits);
    free(counts);
    return status;
}

#endif
