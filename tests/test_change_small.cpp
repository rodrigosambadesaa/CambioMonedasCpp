#include "change_small.h"
#include "algoritmo_cambio.h"
#include <assert.h>
#include <string.h>

#ifdef __cplusplus
#define EMPTY_ARRAY {}
#else
#define EMPTY_ARRAY {0}
#endif

static void put(BigIntArray *array, size_t index, const char *text)
{
    BigInt value = {NULL};
    assert(bigint_init(&value, text));
    assert(bigint_array_set(array, index, &value));
    bigint_free(&value);
}

int main(void)
{
    size_t n = 42;
    BigInt value = {NULL};
    assert(change_from_size(SIZE_MAX, &value));
    assert(change_to_size(&value, SIZE_MAX, &n, 0) && n == SIZE_MAX);
    assert(change_to_size(&value, 7, &n, 1) && n == 7);
    assert(!change_to_size(&value, 7, &n, 0) && n == 7);
    char empty[] = "", malformed[] = "999999x", noncanonical[] = "00";
    BigInt bad[] = {{empty}, {malformed}, {noncanonical}};
    for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); ++i)
    {
        assert(!change_to_size(&bad[i], 7, &n, 0) && n == 7);
        assert(!change_to_size(&bad[i], 7, &n, 1) && n == 7);
    }

    BigIntArray denom = EMPTY_ARRAY, stock = EMPTY_ARRAY, result = EMPTY_ARRAY;
    BigInt covered = {NULL};
    assert(bigint_array_create(&denom, 3) && bigint_array_create(&stock, 3));
    put(&denom, 0, "8");
    put(&denom, 1, "4");
    put(&denom, 2, "8");
    put(&stock, 0, "1");
    put(&stock, 1, "2");
    put(&stock, 2, "0");
    assert(bigint_init(&value, "8"));
    assert(calcular_cambio_cercano_stock_con_rango(&value, &denom, &stock, 0, 2,
                                                  &covered, &result));
    assert(!strcmp(covered.digits, "8") && !strcmp(result.items[0].digits, "1"));
    assert(calcular_cambio_optimo_stock_con_rango(&value, &denom, &stock, 2, 2, &result));
    assert(!strcmp(result.items[1].digits, "2"));
    assert(bigint_init(&value, "16"));
    assert(!calcular_cambio_optimo_stock_con_rango(&value, &denom, &stock, 2, 2, &result));
    assert(!strcmp(result.items[1].digits, "2"));
    assert(calcular_cambio_cercano_stock_con_rango(&value, &denom, &stock, 2, 2,
                                                  &covered, &result));
    assert(!strcmp(covered.digits, "12") && !strcmp(result.items[0].digits, "1") &&
           !strcmp(result.items[1].digits, "1"));
    assert(bigint_init(&value, "0"));
    assert(calcular_cambio_optimo_con_rango(&value, &denom, 0, 2, &result));
    assert(bigint_is_zero(&result.items[0]) && bigint_is_zero(&result.items[1]));
    assert(!calcular_cambio_cercano_con_rango(&value, &denom, 0, 2, &covered, &result));
    assert(!strcmp(covered.digits, "12"));

    assert(bigint_array_create(&denom, 1) && bigint_array_create(&stock, 1));
    put(&denom, 0, "3");
    put(&stock, 0, "400000000000000000000000000000");
    assert(bigint_init(&value, "999999999999999999999999999999"));
    assert(calcular_cambio_optimo_stock_con_rango(&value, &denom, &stock, 0, SIZE_MAX, &result));
    assert(!strcmp(result.items[0].digits, "333333333333333333333333333333"));
    assert(calcular_cambio_cercano_stock_con_rango(&value, &denom, &stock, 3, 4, &covered, &result));
    assert(!strcmp(covered.digits, "12") && !strcmp(result.items[0].digits, "4"));
    assert(!calcular_cambio_optimo_stock_con_rango(&value, &denom, &stock, 3, 4, &result));
    assert(!strcmp(result.items[0].digits, "4"));

    size_t counts[] = {0, SIZE_MAX};
    assert(change_publish_sizes(counts, 2, &result));
    assert(bigint_is_zero(&result.items[0]) &&
           change_to_size(&result.items[1], SIZE_MAX, &n, 0) && n == SIZE_MAX);
    assert(!change_publish_sizes(counts, 0, &result) && result.len == 2);
    bigint_free(&value);
    bigint_free(&covered);
    bigint_array_free(&denom);
    bigint_array_free(&stock);
    bigint_array_free(&result);
    puts("Shared short change and numeric boundary tests passed.");
    return 0;
}
