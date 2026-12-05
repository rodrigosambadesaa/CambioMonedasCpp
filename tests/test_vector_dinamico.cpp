#include <cassert>
#include <cstdint>
#include <climits>
#include <cstdio>
#include "vector_dinamico.h"
#include "bigint.h"
#include <cstring>

int main()
{
    vectorP v = nullptr;
    crear(&v, 0);
    assert(v != nullptr && tamano(&v) == 0);
    {
        vectorP old = v;
        crear(&v, 4);
        assert(v == old && tamano(&v) == 0);
    }
    assert(redimensionar(v, 3));
    assert(recuperar(v, 2) == 0);
    asignar(v, 1, 55);
    assert(recuperar(v, 1) == 55);
    assert(reservar(v, 32));
    assert(capacidad_vector(v) >= 32);
    assert(agregar(v, 17));
    assert(recuperar(v, 3) == 17);
    assert(redimensionar(v, 1));
    assert(redimensionar(v, 5));
    assert(recuperar(v, 1) == 0);
    assert(recuperar(v, 3) == 0);
    if (static_cast<uintmax_t>(ULONG_MAX) > SIZE_MAX / sizeof(TELEMENTO))
        assert(!reservar(v, ULONG_MAX));
    assert(tamano(&v) == 5);
    assert(redimensionar(v, 0));
    assert(agregar(v, 9));
    assert(recuperar(v, 0) == 9);
    liberar(&v);
    liberar(&v);
    assert(v == nullptr);
    // Generic storage and self-aliasing append, including a reallocation.
    struct Pair
    {
        unsigned long first, second;
    };
    crear_bytes(&v, 1, sizeof(Pair));
    assert(v != nullptr && tam_elemento_vector(v) == sizeof(Pair));
    auto *pairs = static_cast<Pair *>(datos(v));
    pairs[0] = {23, 45};
    assert(agregar_bytes(v, pairs));
    pairs = static_cast<Pair *>(datos(v));
    assert(pairs[1].first == 23 && pairs[1].second == 45);
    assert(!agregar(v, 99) && !redimensionar(v, 3));
    assert(redimensionar_bytes(v, 1));
    assert(redimensionar_bytes(v, 3));
    pairs = static_cast<Pair *>(datos(v));
    assert(pairs[0].first == 23 && pairs[1].first == 0 && pairs[2].second == 0);
    liberar(&v);

    BigIntArray big{};
    BigInt value{};
    assert(bigint_array_create(&big, 2));
    assert(bigint_init(&value, "998877665544332211"));
    assert(bigint_array_set(&big, 1, &value));
    assert(bigint_array_resize(&big, 9));
    assert(big.len == 9 && std::strcmp(big.items[1].digits, value.digits) == 0);
    assert(std::strcmp(big.items[8].digits, "0") == 0);
    assert(!bigint_array_resize(&big, SIZE_MAX));
    assert(big.len == 9 && std::strcmp(big.items[1].digits, value.digits) == 0);
    assert(bigint_array_resize(&big, 1));
    assert(bigint_array_resize(&big, 0) && big.items == nullptr);
    assert(bigint_array_resize(&big, 3));
    assert(std::strcmp(big.items[2].digits, "0") == 0);
    bigint_free(&value);
    bigint_array_free(&big);
    std::puts("C++ generic vector and BigInt resize: OK");
}
