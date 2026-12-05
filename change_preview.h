#ifndef CHANGE_PREVIEW_H
#define CHANGE_PREVIEW_H

#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include "bigint.h"
#include "algoritmo_cambio.h"
#include "moneda_gestion.h"

/* Stable read-only protocol for native graphical frontends.
 * EXACT or NEAR, covered amount, then denomination:count:stock per line.
 * NONE means no feasible solution. Invalid inputs return a nonzero status.
 * No translated strings or truncated CSV detail appear on stdout. */
static int preview_digits(const char *text)
{
    return text && *text && strspn(text, "0123456789") == strlen(text);
}

static int preview_count(const char *text, size_t *value)
{
    size_t number = 0;
    if (!preview_digits(text))
        return 0;
    for (; *text; ++text)
    {
        size_t digit = (size_t)(*text - '0');
        if (number > (SIZE_MAX - digit) / 10)
            return 0;
        number = number * 10 + digit;
    }
    if (number == SIZE_MAX)
        return 0;
    *value = number;
    return 1;
}

static int preview_currency_key(const char *text)
{
    return text && *text &&
           strspn(text, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_") ==
               strlen(text);
}

static int run_change_preview(int argc, char **argv)
{
    BigInt amount, covered;
    BigIntArray denom, stock, solution;
    memset(&amount, 0, sizeof(amount));
    memset(&covered, 0, sizeof(covered));
    memset(&denom, 0, sizeof(denom));
    memset(&stock, 0, sizeof(stock));
    memset(&solution, 0, sizeof(solution));
    size_t minimum = 0, maximum = SIZE_MAX;
    int limited = 0, exact = 0, solved = 0, ok = 0;

    /* --preview-change CURRENCY AMOUNT limited|unlimited MIN MAX|unbounded */
    if (argc != 7 || !preview_currency_key(argv[2]) || !preview_digits(argv[3]) ||
        !preview_count(argv[5], &minimum) ||
        (strcmp(argv[6], "unbounded") != 0 && !preview_count(argv[6], &maximum)) ||
        minimum > maximum)
        goto cleanup;
    limited = strcmp(argv[4], "limited") == 0;
    if (!limited && strcmp(argv[4], "unlimited") != 0)
        goto cleanup;

    if (!bigint_init(&amount, argv[3]) || !cargar_denominaciones_moneda(argv[2], &denom) ||
        !cargar_stock_moneda(argv[2], &stock) || !denom.len || denom.len != stock.len)
        goto cleanup;
    for (size_t i = 0; i < denom.len; ++i)
        if (!preview_digits(denom.items[i].digits) || !preview_digits(stock.items[i].digits) ||
            bigint_is_zero(&denom.items[i]) ||
            (i && bigint_compare(&denom.items[i - 1], &denom.items[i]) <= 0))
            goto cleanup;

    exact = limited
                ? calcular_cambio_optimo_stock_con_rango(&amount, &denom, &stock, minimum, maximum,
                                                         &solution)
                : calcular_cambio_optimo_con_rango(&amount, &denom, minimum, maximum, &solution);
    solved = exact;
    if (exact)
    {
        if (!bigint_init(&covered, amount.digits))
            goto cleanup;
    }
    else
        solved = limited ? calcular_cambio_cercano_stock_con_rango(&amount, &denom, &stock, minimum,
                                                                   maximum, &covered, &solution)
                         : calcular_cambio_cercano_con_rango(&amount, &denom, minimum, maximum,
                                                             &covered, &solution);

    if (!solved)
    {
        ok = puts("NONE") >= 0;
        goto cleanup;
    }
    if (solution.len != denom.len || !preview_digits(covered.digits))
        goto cleanup;
    for (size_t i = 0; i < solution.len; ++i)
        if (!preview_digits(solution.items[i].digits))
            goto cleanup;
    if (printf("%s\n%s\n", exact ? "EXACT" : "NEAR", covered.digits) < 0)
        goto cleanup;
    for (size_t i = 0; i < denom.len; ++i)
        if (printf("%s:%s:%s\n", denom.items[i].digits, solution.items[i].digits,
                   stock.items[i].digits) < 0)
            goto cleanup;
    ok = 1;

cleanup:
    if (fflush(stdout) != 0)
        ok = 0;
    bigint_array_free(&solution);
    bigint_array_free(&stock);
    bigint_array_free(&denom);
    bigint_free(&covered);
    bigint_free(&amount);
    if (!ok)
        fputs("Invalid change preview or resource failure.\n", stderr);
    return ok ? EXIT_SUCCESS : EXIT_FAILURE;
}
#endif
