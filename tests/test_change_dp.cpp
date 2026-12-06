#include "change_dp.h"
#include "algoritmo_cambio.h"
#include <assert.h>
#include <string.h>

#ifdef __cplusplus
#define EMPTY_ARRAY {}
#else
#define EMPTY_ARRAY {0}
#endif

static size_t number(const BigInt *value)
{
    size_t result = 0;
    assert(change_to_size(value, SIZE_MAX, &result, 0));
    return result;
}

int main(void)
{
    size_t values[] = {4, 3, 1}, stock[] = {10, 100000, 100000};
    size_t counts[3] = {0}, covered = 0;
    assert(change_dp_minimum(49999, values, NULL, 3, SIZE_MAX, 0, &covered, counts) == 1);
    assert(covered == 49999 && counts[0] == 12499 && counts[1] == 1 && counts[2] == 0);
    assert(change_dp_minimum(49999, values, NULL, 3, 10000, 1, &covered, counts) == 1);
    assert(covered == 40000 && counts[0] == 10000);
    assert(change_dp_minimum(49999, values, stock, 3, SIZE_MAX, 0, &covered, counts) == 1);
    assert(covered == 49999 && counts[0] == 10 && counts[1] == 16653 && counts[2] == 0);
    assert(change_dp_minimum(49999, values, stock, 3, 10000, 1, &covered, counts) == 1);
    assert(covered == 30010 && counts[0] == 10 && counts[1] == 9990 && counts[2] == 0);
    assert(change_dp_minimum(49999, values, stock, 3, 10000, 0, &covered, counts) == 0);
    assert(covered == 30010 && counts[1] == 9990);
    assert(change_dp_minimum(0, values, stock, 3, 0, 0, &covered, counts) == 1);
    assert(covered == 0 && counts[0] == 0 && counts[1] == 0 && counts[2] == 0);
    assert(change_dp_minimum(0, values, stock, 3, 0, 1, &covered, counts) == 0);
    values[0] = 0;
    assert(change_dp_minimum(5, values, stock, 3, 3, 1, &covered, counts) == -1);
    values[0] = 4;
    assert(change_dp_minimum(CHANGE_DP_MAX_AMOUNT + 1, values, stock, 3, 3, 1,
                             &covered, counts) == -1);

    // Exercise the public paths, not only the shared function. In C the
    // former amount×piece-count table would require several gigabytes here.
    BigIntArray denom = EMPTY_ARRAY, limits = EMPTY_ARRAY, result = EMPTY_ARRAY;
    BigInt amount = {NULL}, paid = {NULL};
    assert(change_publish_sizes(values, 3, &denom));
    assert(change_publish_sizes(stock, 3, &limits));
    assert(change_from_size(49999, &amount));
    assert(calcular_cambio_optimo_con_rango(&amount, &denom, 0, SIZE_MAX, &result));
    assert(number(&result.items[0]) == 12499 && number(&result.items[1]) == 1);
    assert(calcular_cambio_cercano_con_rango(&amount, &denom, 0, 10000, &paid, &result));
    assert(number(&paid) == 40000 && number(&result.items[0]) == 10000);
    assert(calcular_cambio_optimo_stock_con_rango(&amount, &denom, &limits, 0, SIZE_MAX, &result));
    assert(number(&result.items[0]) == 10 && number(&result.items[1]) == 16653);
    assert(calcular_cambio_cercano_stock_con_rango(&amount, &denom, &limits, 0, 10000,
                                                  &paid, &result));
    assert(number(&paid) == 30010 && number(&result.items[1]) == 9990);
    assert(!calcular_cambio_optimo_stock_con_rango(&amount, &denom, &limits, 0, 10000, &result));
    assert(number(&result.items[1]) == 9990 && number(&paid) == 30010);

    bigint_free(&amount);
    bigint_free(&paid);
    bigint_array_free(&denom);
    bigint_array_free(&limits);
    bigint_array_free(&result);
    puts("Shared minimum DP: bounded, unlimited, exact, nearest and resource guard passed.");
    return 0;
}
