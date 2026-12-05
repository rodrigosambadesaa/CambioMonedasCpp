/* Shared public inventory-vector and failure-atomicity contract.
 * Execute in an isolated temporary working directory. */
#include "moneda_gestion.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static BigIntArray view(BigInt *items, size_t length)
{
    BigIntArray result = {};
    result.items = items;
    result.len = length;
    return result;
}

static void write_file(const char *path, const char *contents)
{
    FILE *file = fopen(path, "wb");
    assert(file);
    assert(fputs(contents, file) >= 0);
    assert(fclose(file) == 0);
}

static void check_file(const char *path, const char *expected)
{
    char buffer[256];
    FILE *file = fopen(path, "rb");
    assert(file);
    size_t n = fread(buffer, 1, sizeof(buffer) - 1, file);
    assert(!ferror(file));
    assert(feof(file));
    assert(fclose(file) == 0);
    buffer[n] = '\0';
    assert(strcmp(buffer, expected) == 0);
}

int main(void)
{
    BigInt denominations[] = {{(char *)"5"}, {(char *)"3"}, {(char *)"1"}};
    BigInt stock[] = {{(char *)"4"}, {(char *)"2"}, {(char *)"0"}};
    BigIntArray d = view(denominations, 3), s = view(stock, 3);
    assert(validar_vectores_moneda(&d, &s));
    assert(!validar_vectores_moneda(NULL, &s));
    assert(!validar_vectores_moneda(&d, NULL));
    BigIntArray short_stock = view(stock, 2), empty = view(NULL, 0);
    assert(!validar_vectores_moneda(&d, &short_stock));
    assert(!validar_vectores_moneda(&empty, &empty));
    const char *invalid[] = {NULL, "", "01", "-1", "1x", " 1"};
    for (size_t i = 0; i < sizeof(invalid) / sizeof(invalid[0]); ++i)
    {
        stock[2].digits = (char *)invalid[i];
        assert(!validar_vectores_moneda(&d, &s));
        stock[2].digits = (char *)"0";
        denominations[2].digits = (char *)invalid[i];
        assert(!validar_vectores_moneda(&d, &s));
        denominations[2].digits = (char *)"1";
    }
    denominations[2].digits = (char *)"0";
    assert(!validar_vectores_moneda(&d, &s));
    denominations[2].digits = (char *)"3";
    assert(!validar_vectores_moneda(&d, &s));
    denominations[2].digits = (char *)"9";
    assert(!validar_vectores_moneda(&d, &s));
    denominations[2].digits = (char *)"1";

    const char *valid = "euro\n5\n3\n1\ndolar\n10\n1\n";
    const char *persisted = "euro\n4\n2\n-1\ndolar\n1\n2\n";
    const char *bad[] = {"euro\n5\n3\n0\ndolar\n10\n1\n", "euro\n5\n3\n3\ndolar\n10\n1\n",
                         "euro\n5\n3\n9\ndolar\n10\n1\n"};
    write_file("stock.txt", persisted);
    write_file("monedas.txt", valid);
    assert(validar_consistencia_moneda("euro"));
    BigIntArray output = {};
    assert(bigint_array_create(&output, 1));
    BigInt sentinel = {0};
    assert(bigint_init(&sentinel, "777"));
    assert(bigint_array_set(&output, 0, &sentinel));
    for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); ++i)
    {
        write_file("monedas.txt", bad[i]);
        assert(!validar_consistencia_moneda("euro"));
        assert(!actualizar_stock_moneda("euro", &s));
        assert(!consumir_stock_moneda_transaccional("euro", &s, &output));
        assert(!ajustar_stock_moneda_transaccional("euro", 0, &sentinel, 1, &output));
        assert(!ajustar_stock_lote_transaccional("euro", &s, 1, &output));
        assert(!intercambiar_stock_moneda_transaccional("euro", &s, &s, &output));
        assert(output.len == 1 && strcmp(output.items[0].digits, "777") == 0);
        check_file("stock.txt", persisted);
    }
    write_file("monedas.txt", valid);
    assert(validar_consistencia_moneda("euro"));
    assert(ajustar_stock_moneda_transaccional("euro", 0, &sentinel, 1, &output));
    assert(output.len == 3 && strcmp(output.items[0].digits, "781") == 0);
    bigint_free(&sentinel);
    bigint_array_free(&output);
    puts("PASS: loaded vector validation and atomic rejection of invalid denominations");
    return 0;
}
