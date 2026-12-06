#include "moneda_gestion.h"
#include <stdio.h>
#include <string.h>

int main(int argc, char **argv)
{
    if (argc != 3)
        return 2;
#ifdef __cplusplus
    BigIntArray stock{}, result{};
    BigInt one{};
#else
    BigIntArray stock = {0}, result = {0};
    BigInt one = {0};
#endif
    int ok = bigint_array_create(&stock, 2) && bigint_init(&stock.items[0], argv[2]) &&
             bigint_init(&one, "1") && bigint_array_create(&result, 1) &&
             bigint_init(&result.items[0], "42");
    if (!ok)
        goto done;

    if (strcmp(argv[1], "reject-write") == 0)
        ok = !actualizar_stock_moneda("euro", &stock);
    else if (strcmp(argv[1], "reject-load") == 0)
        ok = !cargar_stock_moneda("euro", &result) && result.len == 1 &&
             strcmp(result.items[0].digits, "42") == 0;
    else
    {
        ok = cargar_stock_moneda("euro", &result) && result.len == 2 &&
             strcmp(result.items[0].digits, argv[2]) == 0 &&
             strcmp(result.items[1].digits, "7") == 0;
        if (ok)
            ok = ajustar_stock_moneda_transaccional("euro", 1, &one, 1, &result) &&
                 result.len == 2 && strcmp(result.items[0].digits, argv[2]) == 0 &&
                 strcmp(result.items[1].digits, "8") == 0;
    }

done:
    bigint_array_free(&stock);
    bigint_array_free(&result);
    bigint_free(&one);
    if (!ok)
        fprintf(stderr, "Native stock precision contract failed: %s\n", argv[1]);
    return ok ? 0 : 1;
}
