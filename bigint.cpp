#include <ctype.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include "bigint.h"

/* Return an independently owned, NUL-terminated copy. The caller must free it. */
static char *duplicar(const char *s)
{
    size_t len;
    char *copia;

    if (s == NULL)
        return NULL;

    len = strlen(s) + 1;
    copia = (char *)malloc(len);
    if (copia == NULL)
        return NULL;

    memcpy(copia, s, len);
    return copia;
}

/* The public numeric grammar accepts only nonempty decimal digit strings. */
static int texto_valido_entero_no_negativo(const char *text)
{
    size_t i;

    if (text == NULL || *text == '\0')
        return 0;

    for (i = 0; text[i] != '\0'; i++)
    {
        if (text[i] < '0' || text[i] > '9')
            return 0;
    }

    return 1;
}

/* The public struct owns a canonical ASCII decimal representation.
 * Reject malformed operands at the arithmetic boundary, particularly
 * noncanonical zero divisors that could break the long division invariant.
 */
static int bigint_valido(const BigInt *n)
{
    return n && texto_valido_entero_no_negativo(n->digits) &&
        (n->digits[0] != '0' || n->digits[1] == '\0');
}

static char *normalizar(const char *text)
{
    size_t i = 0;

    /* Reject absent or empty text before accessing the first digit. */
    if (text == NULL || *text == '\0')
        return NULL;

    while (text[i] == '0' && text[i + 1] != '\0')
        i++;

    return duplicar(text + i);
}

int bigint_init(BigInt *n, const char *text)
{
    char *normalizado;

    if (n == NULL || !texto_valido_entero_no_negativo(text))
        return 0;

    normalizado = normalizar(text);
    if (normalizado == NULL)
        return 0;

    /* Duplicate before freeing: alias-safe reinitialization with no leak. */
    free(n->digits);
    n->digits = normalizado;
    return 1;
}

/* Copy before replacement: self-assignment and allocation failures are safe. */
int bigint_set(BigInt *dest, const BigInt *src)
{
    char *copia;

    if (dest == NULL || !bigint_valido(src))
        return 0;

    copia = duplicar(src->digits);
    if (copia == NULL)
        return 0;

    free(dest->digits);
    dest->digits = copia;
    return 1;
}

void bigint_free(BigInt *n)
{
    if (n == NULL)
        return;

    free(n->digits);
    n->digits = NULL;
}

/* Canonical decimal representations compare first by length, then lexically. */
int bigint_compare(const BigInt *a, const BigInt *b)
{
    size_t la;
    size_t lb;
    int cmp;

    if (a == NULL || b == NULL || a->digits == NULL || b->digits == NULL)
        return 0;

    la = strlen(a->digits);
    lb = strlen(b->digits);

    if (la < lb)
        return -1;
    if (la > lb)
        return 1;

    cmp = strcmp(a->digits, b->digits);
    if (cmp < 0)
        return -1;
    if (cmp > 0)
        return 1;
    return 0;
}

int bigint_is_zero(const BigInt *n)
{
    return n != NULL && n->digits != NULL && strcmp(n->digits, "0") == 0;
}

int bigint_add(const BigInt *a, const BigInt *b, BigInt *out)
{
    size_t la;
    size_t lb;
    size_t maxlen;
    char *tmp;
    int carry = 0;

    if (out == NULL || !bigint_valido(a) || !bigint_valido(b))
        return 0;

    la = strlen(a->digits);
    lb = strlen(b->digits);
    maxlen = la > lb ? la : lb;

    if (maxlen > SIZE_MAX - 2)
        return 0;
    tmp = (char *)malloc(maxlen + 2);
    if (tmp == NULL)
        return 0;

    tmp[maxlen + 1] = '\0';

    for (size_t k = 0; k < maxlen; k++)
    {
        int da = (la > k) ? (a->digits[la - 1 - k] - '0') : 0;
        int db = (lb > k) ? (b->digits[lb - 1 - k] - '0') : 0;
        int s = da + db + carry;
        tmp[maxlen - k] = (char)('0' + (s % 10));
        carry = s / 10;
    }

    tmp[0] = (char)('0' + carry);

    {
        BigInt res = {0};
        char *norm = carry ? duplicar(tmp) : duplicar(tmp + 1);
        free(tmp);
        if (norm == NULL)
            return 0;
        res.digits = norm;
        bigint_free(out);
        *out = res;
    }

    return 1;
}

int bigint_subtract(const BigInt *a, const BigInt *b, BigInt *out)
{
    size_t la;
    size_t lb;
    char *tmp;
    int borrow = 0;

    if (out == NULL || !bigint_valido(a) || !bigint_valido(b))
        return 0;

    if (bigint_compare(a, b) < 0)
        return 0;

    la = strlen(a->digits);
    lb = strlen(b->digits);

    tmp = (char *)malloc(la + 1);
    if (tmp == NULL)
        return 0;

    tmp[la] = '\0';

    for (size_t k = 0; k < la; k++)
    {
        int da = a->digits[la - 1 - k] - '0';
        int db = (lb > k) ? (b->digits[lb - 1 - k] - '0') : 0;
        int d = da - db - borrow;

        if (d < 0)
        {
            d += 10;
            borrow = 1;
        }
        else
        {
            borrow = 0;
        }

        tmp[la - 1 - k] = (char)('0' + d);
    }

    {
        BigInt res = {0};
        char *norm = normalizar(tmp);
        free(tmp);
        if (norm == NULL)
            return 0;
        res.digits = norm;
        bigint_free(out);
        *out = res;
    }

    return 1;
}

int bigint_multiply(const BigInt *a, const BigInt *b, BigInt *out)
{
    size_t la;
    size_t lb;
    int *acc;
    size_t n;
    char *tmp;

    if (out == NULL || !bigint_valido(a) || !bigint_valido(b))
        return 0;

    /* bigint_init replaces a live output safely, even for a zero product. */
    if (bigint_is_zero(a) || bigint_is_zero(b))
        return bigint_init(out, "0");

    la = strlen(a->digits);
    lb = strlen(b->digits);

    /* A product of la and lb decimal digits needs at most la + lb digits.
       Check both the terminator and the accumulator allocation before doing
       any addition or multiplication in size_t. On failure, out stays intact. */
    if (la > SIZE_MAX - lb || la + lb == SIZE_MAX)
        return 0;
    n = la + lb;
    if (n > SIZE_MAX / sizeof(*acc))
        return 0;

    acc = (int *)calloc(n, sizeof(*acc));
    if (acc == NULL)
        return 0;

    /* Schoolbook multiplication with immediate carry propagation.
       Each accumulator cell is always in [0,9]. Each inner iteration
       sums a digit product (<=81), a stored digit (<=9) and carry (<=9).
       Thus the maximum intermediate value is 99 regardless of input length.
       The earlier delayed-carry algorithm could overflow int for huge inputs.
       Iterate least significant digits first, preserving the decimal layout. */
    for (size_t i = la; i > 0; --i)
    {
        int da = a->digits[i - 1] - '0';
        int carry = 0;
        for (size_t k = lb; k > 0; --k)
        {
            size_t index = i + k - 1;
            int db = b->digits[k - 1] - '0';
            int current = acc[index] + da * db + carry;
            acc[index] = current % 10;
            carry = current / 10;
        }

        /* Earlier rows never write to i-1, so this cell is still zero.
           The next row consumes it during its own inner loop. */
        acc[i - 1] = carry;
    }

    tmp = (char *)malloc(n + 1);
    if (tmp == NULL)
    {
        free(acc);
        return 0;
    }

    for (size_t k = 0; k < n; k++)
        tmp[k] = (char)('0' + acc[k]);
    tmp[n] = '\0';

    free(acc);

    {
        BigInt res = {0};
        char *norm = normalizar(tmp);
        free(tmp);
        if (norm == NULL)
            return 0;
        res.digits = norm;
        bigint_free(out);
        *out = res;
    }

    return 1;
}

/* Fast path for a positive divisor fitting in 32 bits. Parsing is exact
 * and stops at overflow, leaving the general arbitrary-precision path
 * available. Valid canonical operands are checked by the public entry.
 */
static int divisor_uint32(const BigInt *divisor, uint32_t *value)
{
    uint32_t parsed = 0;
    for (const char *p = divisor->digits; *p; ++p)
    {
        uint32_t digit = (uint32_t)(*p - '0');
        if (parsed > (UINT32_MAX - digit) / 10u)
            return 0;
        parsed = parsed * 10u + digit;
    }
    *value = parsed;
    return parsed != 0;
}

/* Decimal long division with a bounded machine-word remainder. The invariant
 * 0 <= rest < divisor ensures rest*10+digit fits in uint64_t, even for
 * UINT32_MAX. Each quotient digit is in [0,9]. There are no per-digit
 * allocations, and the original operands stay alive until both outputs
 * have been prepared, including when quotient/remainder alias the inputs.
 */
static int dividir_uint32(const BigInt *dividend, uint32_t divisor,
                          BigInt *quotient, BigInt *remainder)
{
    size_t length = strlen(dividend->digits);
    if (length == SIZE_MAX)
        return 0;

    char *digits = (char *)malloc(length + 1);
    if (!digits)
        return 0;

    uint64_t rest = 0;
    for (size_t i = 0; i < length; ++i)
    {
        uint64_t current = rest * 10u +
                           (uint64_t)(dividend->digits[i] - '0');
        digits[i] = (char)('0' + current / divisor);
        rest = current % divisor;
    }
    digits[length] = '\0';

    /* Remove leading zeros in place; preserve one digit for zero. */
    size_t first = 0;
    while (first + 1 < length && digits[first] == '0')
        ++first;
    if (first)
        memmove(digits, digits + first, length - first + 1);

    /* A uint32 remainder needs at most ten decimal digits plus NUL. */
    char remainder_text[11];
    size_t offset = sizeof(remainder_text) - 1;
    remainder_text[offset] = '\0';
    do
    {
        remainder_text[--offset] = (char)('0' + rest % 10u);
        rest /= 10u;
    } while (rest);

    BigInt staged_remainder = {0};
    if (!bigint_init(&staged_remainder, remainder_text + offset))
    {
        free(digits);
        return 0;
    }

    bigint_free(quotient);
    bigint_free(remainder);
    quotient->digits = digits;
    *remainder = staged_remainder;
    return 1;
}

/* Compare normalized decimal buffers with their known lengths. The long
 * division loop already guarantees canonical digits, so repeatedly calling
 * the public validating API would only rescan the same memory.
 */
static int comparar_digitos(const char *left, size_t left_len,
                            const char *right, size_t right_len)
{
    if (left_len != right_len)
        return left_len < right_len ? -1 : 1;
    return memcmp(left, right, left_len);
}

/* Strip redundant leading zeros without allocating. The supplied length
 * includes digits only; the terminator is copied as part of the move.
 */
static size_t normalizar_en_buffer(char *digits, size_t length)
{
    size_t first = 0;
    while (first + 1 < length && digits[first] == '0')
        ++first;
    if (first)
        memmove(digits, digits + first, length - first + 1);
    return length - first;
}

/* Subtract divisor from the mutable remainder in place. The caller has
 * proved remainder >= divisor; no unsigned index can underflow, and a
 * final borrow is impossible for canonical decimal operands.
 */
static size_t restar_en_buffer(char *rest, size_t rest_len,
                               const char *divisor, size_t divisor_len)
{
    size_t i = rest_len;
    size_t j = divisor_len;
    int borrow = 0;
    while (i > 0)
    {
        --i;
        int right = j ? divisor[--j] - '0' : 0;
        int digit = rest[i] - '0' - right - borrow;
        borrow = digit < 0;
        if (borrow)
            digit += 10;
        rest[i] = (char)('0' + digit);
    }
    return normalizar_en_buffer(rest, rest_len);
}

/* General decimal long division with reusable storage.
 *
 * Invariant: before consuming each input digit, 0 <= remainder < divisor.
 * Appending the next digit computes remainder*10 + digit exactly, requiring
 * at most one more digit than the divisor. At most nine subtractions are
 * needed to restore the invariant and determine the next quotient digit.
 *
 * Both buffers are allocated before entering the loop. There are no
 * per-digit allocations, temporary BigInts or repeated multiplications.
 * Auxiliary storage is O(dividend digits + min(dividend digits, divisor
 * digits)); the remainder buffer never grows with the quotient.
 *
 * The caller's operands and destinations stay intact until the complete
 * quotient and remainder have been obtained. This permits either output
 * to alias an input, as long as quotient and remainder are distinct.
 */
static int dividir_decimal(const BigInt *a, const BigInt *b,
                           BigInt *quotient, BigInt *remainder)
{
    const size_t la = strlen(a->digits);
    const size_t lb = strlen(b->digits);
    const size_t shorter = la < lb ? la : lb;
    if (la == SIZE_MAX || shorter > SIZE_MAX - 2)
        return 0;

    char *qdigits = (char *)malloc(la + 1);
    if (!qdigits)
        return 0;

    /* Capacity includes one possible extra digit and the NUL terminator. */
    const size_t capacity = shorter + 2;
    char *rest = (char *)malloc(capacity);
    if (!rest)
    {
        free(qdigits);
        return 0;
    }

    size_t rest_len = 1;
    rest[0] = '0';
    rest[1] = '\0';

    for (size_t i = 0; i < la; ++i)
    {
        if (rest_len == 1 && rest[0] == '0')
        {
            rest[0] = a->digits[i];
        }
        else
        {
            /* The invariant guarantees room; keep the defensive check
             * so an internal regression cannot write outside the buffer. */
            if (rest_len >= capacity - 1)
                goto fail;
            rest[rest_len++] = a->digits[i];
            rest[rest_len] = '\0';
        }

        unsigned qdigit = 0;
        while (comparar_digitos(rest, rest_len, b->digits, lb) >= 0)
        {
            if (qdigit == 9)
                goto fail; /* A tenth subtraction violates the invariant. */
            rest_len = restar_en_buffer(rest, rest_len, b->digits, lb);
            ++qdigit;
        }
        qdigits[i] = (char)('0' + qdigit);
    }

    qdigits[la] = '\0';
    normalizar_en_buffer(qdigits, la);

    /* No further fallible operations after the commit point. */
    bigint_free(quotient);
    bigint_free(remainder);
    quotient->digits = qdigits;
    remainder->digits = rest;
    return 1;

fail:
    free(qdigits);
    free(rest);
    return 0;
}

/* Divide canonical, nonnegative operands without narrowing their value.
 * The word path is linear; all other divisors use the reusable buffers.
 */
int bigint_divmod(const BigInt *a, const BigInt *b, BigInt *quotient, BigInt *remainder)
{
    if (!quotient || !remainder || quotient == remainder ||
        !bigint_valido(a) || !bigint_valido(b) || bigint_is_zero(b))
        return 0;

    uint32_t small_divisor;
    if (divisor_uint32(b, &small_divisor))
        return dividir_uint32(a, small_divisor, quotient, remainder);

    return dividir_decimal(a, b, quotient, remainder);
}

int bigint_array_create(BigIntArray *arr, size_t len)
{
    if (arr == NULL || len == 0 || len > SIZE_MAX / sizeof(BigInt))
        return 0;

    /* Construct separately so a failed allocation leaves the caller's
       existing array untouched; replace it only when fully initialized. */
    BigIntArray replacement = {0};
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
