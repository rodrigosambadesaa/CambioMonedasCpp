#include "bigint.h"
#include <cassert>
#include <cstring>
#include <iostream>
#include <string>

static void test_bigint_word_division()
{
    BigInt a{}, b{}, q{}, r{}, expected{};
    std::string huge(10000, '9'), ones(10000, '1');
    assert(bigint_init(&a, huge.c_str()) && bigint_init(&b, "9"));
    assert(bigint_divmod(&a, &b, &q, &r));
    assert(std::string(q.digits) == ones && std::strcmp(r.digits, "0") == 0);

    assert(bigint_init(&expected, "123456789012345678901234567890"));
    const char *divisors[] = {"1", "4294967295", "4294967296"};
    const char *remainders[] = {"0", "4294967294", "4294967295"};
    for (size_t i = 0; i < 3; ++i)
    {
        assert(bigint_init(&b, divisors[i]) && bigint_init(&r, remainders[i]));
        assert(bigint_multiply(&expected, &b, &a) && bigint_add(&a, &r, &a));
        assert(bigint_divmod(&a, &b, &a, &b));
        assert(std::strcmp(a.digits, expected.digits) == 0);
        assert(std::strcmp(b.digits, remainders[i]) == 0);
    }

    bigint_free(&a);
    bigint_free(&b);
    bigint_free(&q);
    bigint_free(&r);
    bigint_free(&expected);
}

static void test_bigint_general_division_buffers()
{
    BigInt divisor{}, expected{}, dividend{}, rest{}, one{}, q{}, r{};
    std::string divisor_text(128, '9'), quotient_text;
    for (size_t i = 0; i < 300; ++i)
        quotient_text += static_cast<char>('0' + (i % 9) + 1);

    assert(bigint_init(&divisor, divisor_text.c_str()));
    assert(bigint_init(&expected, quotient_text.c_str()));
    assert(bigint_init(&one, "1"));
    assert(bigint_subtract(&divisor, &one, &rest));
    assert(bigint_multiply(&divisor, &expected, &dividend));
    assert(bigint_add(&dividend, &rest, &dividend));
    assert(bigint_divmod(&dividend, &divisor, &q, &r));
    assert(std::strcmp(q.digits, expected.digits) == 0);
    assert(std::strcmp(r.digits, rest.digits) == 0);

    assert(bigint_divmod(&rest, &divisor, &q, &r));
    assert(bigint_is_zero(&q));
    assert(std::strcmp(r.digits, rest.digits) == 0);
    assert(bigint_divmod(&divisor, &divisor, &q, &r));
    assert(std::strcmp(q.digits, "1") == 0 && bigint_is_zero(&r));

    // Swapped aliases must not overwrite an unread operand.
    assert(bigint_divmod(&dividend, &divisor, &divisor, &dividend));
    assert(std::strcmp(divisor.digits, expected.digits) == 0);
    assert(std::strcmp(dividend.digits, rest.digits) == 0);

    bigint_free(&divisor);
    bigint_free(&expected);
    bigint_free(&dividend);
    bigint_free(&rest);
    bigint_free(&one);
    bigint_free(&q);
    bigint_free(&r);
}

int main() {
    test_bigint_general_division_buffers();
    test_bigint_word_division();
    BigInt source{}, left{}, zero{}, result{}, quotient{}, remainder{};
    assert(bigint_init(&source, "001234567890123456789012345678901234567890"));
    assert(bigint_init(&left, "777"));
    // Replacing a live value must release the old buffer.
    assert(bigint_init(&left, source.digits));
    assert(std::strcmp(left.digits, "1234567890123456789012345678901234567890") == 0);
    // Self-alias initialization must duplicate before freeing.
    assert(bigint_init(&left, left.digits));
    assert(std::strcmp(left.digits, "1234567890123456789012345678901234567890") == 0);
    assert(bigint_init(&zero, "0"));
    assert(bigint_init(&result, "99999999999999999"));
    assert(bigint_multiply(&left, &zero, &result));
    assert(std::strcmp(result.digits, "0") == 0);
    // An existing destination must be replaced without leaks or double free.
    assert(bigint_add(&left, &left, &result));
    assert(bigint_divmod(&result, &left, &quotient, &remainder));
    assert(std::strcmp(quotient.digits, "2") == 0);
    assert(std::strcmp(remainder.digits, "0") == 0);
    // Arithmetic must remain exact far beyond 64 bits, without leaking
    // intermediate allocations even for a ten-thousand-digit carry chain.
    BigInt big{}, one{}, large_sum{};
    std::string large(10000, '9');
    assert(bigint_init(&big, large.c_str()));
    assert(bigint_init(&one, "1"));
    assert(bigint_add(&big, &one, &large_sum));
    assert(std::string(large_sum.digits) == "1" + std::string(10000, '0'));
    bigint_free(&big);
    bigint_free(&one);
    bigint_free(&large_sum);
    BigIntArray array{};
    assert(bigint_array_create(&array, 3));
    assert(bigint_array_set(&array, 0, &left));
    assert(bigint_array_create(&array, 2));
    assert(array.len == 2 && std::strcmp(array.items[0].digits, "0") == 0);
    // The C and C++ public structs must reject invalid representations.
    assert(bigint_init(&result, "777"));
    assert(bigint_init(&remainder, "888"));
    const char *invalid[] = {"", "x", "00", "-1", "1x", "\xff"};
    for (const char *text : invalid)
    {
        BigInt malformed{const_cast<char *>(text)};
        assert(!bigint_set(&result, &malformed));
        assert(!bigint_add(&left, &malformed, &result));
        assert(!bigint_subtract(&left, &malformed, &result));
        assert(!bigint_multiply(&left, &malformed, &result));
        assert(!bigint_divmod(&left, &malformed, &result, &remainder));
        assert(std::strcmp(result.digits, "777") == 0);
        assert(std::strcmp(remainder.digits, "888") == 0);
    }
    assert(!bigint_init(&result, "\xff"));
    BigIntArray fresh{};
    assert(bigint_array_resize(&fresh, 0));
    assert(bigint_array_resize(&fresh, 3));
    assert(fresh.len == 3 && std::strcmp(fresh.items[2].digits, "0") == 0);
    bigint_array_free(&fresh);
    bigint_array_free(&array);
    bigint_array_free(&array);
    bigint_free(&source);
    bigint_free(&left);
    bigint_free(&zero);
    bigint_free(&result);
    bigint_free(&quotient);
    bigint_free(&remainder);
    std::cout << "PASS: BigInt ownership/reinitialize/zero-multiply/recreate\n";
}
