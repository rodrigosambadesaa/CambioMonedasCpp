#include <assert.h>
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "vector_dinamico.h"
#include "bigint.h"

typedef struct
{
    unsigned long first, second;
} Pair;

static void test_integer_vector(void)
{
    vectorP v = NULL;
    assert(tamano(&v) == 0 && tamano(NULL) == 0);
    assert(datos(NULL) == NULL && capacidad_vector(NULL) == 0);
    assert(tam_elemento_vector(NULL) == 0);
    assert(!reservar(NULL, 1) && !redimensionar(NULL, 1) && !agregar(NULL, 1));
    crear_bytes(&v, 1, 0);
    assert(v == NULL);
    crear(&v, 0);
    assert(v != NULL && capacidad_vector(v) == 0 && tamano(&v) == 0);
    vectorP old = v;
    crear(&v, 5);
    assert(v == old && tamano(&v) == 0);

    assert(redimensionar(v, 3));
    assert(recuperar(v, 2) == 0);
    asignar(v, 1, 42);
    assert(recuperar(v, 1) == 42);
    assert(reservar(v, 16));
    assert(capacidad_vector(v) >= 16);
    assert(agregar_bytes(v, (TELEMENTO *)datos(v) + 1));
    assert(recuperar(v, 3) == 42);
    assert(redimensionar(v, 1));
    assert(redimensionar(v, 4));
    assert(recuperar(v, 1) == 0 && recuperar(v, 3) == 0);
    assert(agregar(v, 9) && recuperar(v, 4) == 9);
    if ((uintmax_t)ULONG_MAX > SIZE_MAX / sizeof(TELEMENTO))
        assert(!reservar_bytes(v, ULONG_MAX));
    assert(tamano(&v) == 5 && recuperar(v, 4) == 9);

    assert(redimensionar(v, 0));
    assert(agregar(v, 9) && recuperar(v, 0) == 9);
    assert(recuperar(v, 1) == 0);
    liberar(&v);
    liberar(&v);
    assert(v == NULL);
}

static void test_generic_vector(void)
{
    vectorP v = NULL;
    crear_bytes(&v, 1, sizeof(Pair));
    assert(v != NULL && tam_elemento_vector(v) == sizeof(Pair));
    Pair *pairs = (Pair *)datos(v);
    pairs[0].first = 23;
    pairs[0].second = 45;
    assert(agregar_bytes(v, pairs));
    pairs = (Pair *)datos(v);
    assert(pairs[1].first == 23 && pairs[1].second == 45);
    assert(!agregar(v, 99) && !redimensionar(v, 3));
    assert(!agregar_bytes(v, NULL));
    assert(redimensionar_bytes(v, 1));
    assert(redimensionar_bytes(v, 3));
    pairs = (Pair *)datos(v);
    assert(pairs[0].first == 23 && pairs[0].second == 45);
    assert(pairs[1].first == 0 && pairs[2].second == 0);
    liberar(&v);
}

static void test_bigint_resize(void)
{
#ifdef __cplusplus
    BigIntArray big{};
    BigInt value{};
#else
    BigIntArray big = {0};
    BigInt value = {0};
#endif
    assert(bigint_array_create(&big, 2));
    assert(bigint_init(&value, "998877665544332211"));
    assert(bigint_array_set(&big, 1, &value));
    char *owned = big.items[1].digits;
    assert(bigint_array_resize(&big, 9));
    assert(big.len == 9 && big.items != NULL);
    assert(big.items[1].digits == owned);
    assert(strcmp(big.items[1].digits, value.digits) == 0);
    assert(strcmp(big.items[8].digits, "0") == 0);
    assert(!bigint_array_resize(&big, SIZE_MAX));
    assert(big.len == 9 && big.items[1].digits == owned);
    assert(strcmp(big.items[1].digits, value.digits) == 0);
    assert(bigint_array_resize(&big, 1) && big.len == 1);
    assert(bigint_array_resize(&big, 0) && big.len == 0);
    assert(bigint_array_resize(&big, 3));
    for (size_t i = 0; i < big.len; ++i)
        assert(strcmp(big.items[i].digits, "0") == 0);
    bigint_free(&value);
    bigint_array_free(&big);
    assert(big.items == NULL && big.len == 0);
}

int main(void)
{
    test_integer_vector();
    test_generic_vector();
    test_bigint_resize();
    puts("Generic vector and BigInt resize: OK");
    return 0;
}
