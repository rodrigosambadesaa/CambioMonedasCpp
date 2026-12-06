#include "bigint_decimal_impl.h"

int bigint_array_create(BigIntArray *arr, size_t len)
{
    if (arr == NULL || len == 0 || len > SIZE_MAX / sizeof(BigInt))
        return 0;

    /* Construct separately so a failed allocation leaves the caller's
       existing array untouched; replace it only when fully initialized. */
    BigIntArray replacement = {};
    replacement.items = (BigInt *)calloc(len, sizeof(BigInt));
    if (replacement.items == NULL)
        return 0;
    replacement.len = len;
    for (size_t i = 0; i < len; ++i)
    {
        if (!bigint_init(&replacement.items[i], "0"))
        {
            bigint_array_free(&replacement);
            return 0;
        }
    }
    bigint_array_free(arr);
    *arr = replacement;
    return 1;
}

int bigint_array_set(BigIntArray *arr, size_t idx, const BigInt *value)
{
    if (arr == NULL || value == NULL || idx >= arr->len)
        return 0;

    return bigint_set(&arr->items[idx], value);
}

/* Resize transactionally: existing element ownership is transferred only
 * after all newly added elements have been initialized. A failed allocation
 * leaves the original array unchanged, including all of its digit pointers.
 * The zero-length state is canonical: items == nullptr, len == 0.
 */
int bigint_array_resize(BigIntArray *arr, size_t new_len)
{
    if (arr == nullptr || new_len > SIZE_MAX / sizeof(BigInt))
        return 0;
    if (new_len == arr->len)
        return 1;
    if (new_len == 0)
    {
        bigint_array_free(arr);
        return 1;
    }

    BigInt *replacement = static_cast<BigInt *>(calloc(new_len, sizeof(BigInt)));
    if (replacement == nullptr)
        return 0;

    const size_t retained = new_len < arr->len ? new_len : arr->len;
    for (size_t i = retained; i < new_len; ++i)
    {
        if (!bigint_init(&replacement[i], "0"))
        {
            for (size_t j = retained; j <= i; ++j)
                bigint_free(&replacement[j]);
            free(replacement);
            return 0;
        }
    }

    // Retained elements transfer ownership of their existing allocations.
    for (size_t i = 0; i < retained; ++i)
        replacement[i] = arr->items[i];
    for (size_t i = retained; i < arr->len; ++i)
        bigint_free(&arr->items[i]);
    free(arr->items);

    arr->items = replacement;
    arr->len = new_len;
    return 1;
}

void bigint_array_free(BigIntArray *arr)
{
    if (arr == NULL)
        return;

    if (arr->items != NULL)
    {
        for (size_t i = 0; i < arr->len; i++)
            bigint_free(&arr->items[i]);
        free(arr->items);
    }

    arr->items = NULL;
    arr->len = 0;
}
