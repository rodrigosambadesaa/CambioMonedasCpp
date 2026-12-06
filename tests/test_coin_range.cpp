#include "coin_range.h"
#include "console_text.h"
#include <assert.h>
#include <stdio.h>

static void check(const char *text, int empty, int space, int valid, size_t min, size_t max)
{
    size_t a = 123, b = 456;
    assert(coin_range_parse(text, empty, space, &a, &b) == valid);
    if (valid)
        assert(a == min && b == max);
    else
        assert(a == 123 && b == 456);
}

int main(void)
{
    const char *invalid[] = {"=", "-", "1-", "-1", "+1", "1--2", "=1-2",
                             "3-2", "1=2", "==2", "1x", "1.2", "１２", "1 2"};
    for (size_t i = 0; i < sizeof(invalid) / sizeof(invalid[0]); ++i)
        check(invalid[i], 0, 0, 0, 0, 0);

    check("", 1, 0, 1, 0, SIZE_MAX);
    check("", 0, 0, 0, 0, 0);
    check(" \t", 1, 1, 1, 0, SIZE_MAX);
    check(" \t", 0, 1, 0, 0, 0);
    check("0", 0, 0, 1, 0, 0);
    check("=0", 0, 0, 1, 0, 0);
    check("0-0", 0, 0, 1, 0, 0);
    check("0-03", 0, 0, 1, 0, 3);
    check(" = 00012 ", 0, 1, 1, 12, 12);
    check(" 1 - 12 ", 0, 1, 1, 1, 12);
    check(" 1 - 12 ", 0, 0, 0, 0, 0);

    char limit[64];
    snprintf(limit, sizeof(limit), "%zu", SIZE_MAX - 1);
    check(limit, 0, 0, 1, 0, SIZE_MAX - 1);
    snprintf(limit, sizeof(limit), "%zu", SIZE_MAX);
    check(limit, 0, 0, 0, 0, 0);
    check("99999999999999999999999999999999999", 0, 0, 0, 0, 0);
    char long_value[513];
    memset(long_value, '0', sizeof(long_value) - 1);
    long_value[sizeof(long_value) - 1] = '\0';
    check(long_value, 0, 0, 1, 0, 0);
    long_value[sizeof(long_value) - 2] = 'x';
    check(long_value, 0, 0, 0, 0, 0);

    size_t a = 123, b = 456;
    const char embedded[] = {'1', '\0', '2'};
    assert(!coin_range_parse_n(embedded, sizeof(embedded), 0, 0, &a, &b));
    assert(!coin_range_parse(NULL, 1, 1, &a, &b));
    assert(!coin_range_parse("1", 0, 0, &a, &a));
    assert(a == 123 && b == 456);

    FILE *input = tmpfile();
    assert(input != NULL);
    assert(fputs("123456789x\n=2\r\n", input) >= 0);
    assert(fputc(0, input) == 0);
    assert(fputs("2\n0", input) >= 0);
    rewind(input);
    char line[8];
    assert(coin_range_read_line(input, line, sizeof(line)) == -1);
    assert(coin_range_read_line(input, line, sizeof(line)) == 1);
    assert(strcmp(line, "=2") == 0);
    assert(coin_range_read_line(input, line, sizeof(line)) == -1);
    assert(coin_range_read_line(input, line, sizeof(line)) == 1);
    assert(strcmp(line, "0") == 0);
    assert(coin_range_read_line(input, line, sizeof(line)) == 0);
    fclose(input);

    char key[32];
    normalizar_clave("DÓLAR", key, sizeof(key));
    assert(strcmp(key, "dolar") == 0);
    normalizar_clave("Ñü", key, sizeof(key));
    assert(strcmp(key, "nu") == 0);
    normalizar_clave("D\xD3LAR", key, sizeof(key));
    assert(strcmp(key, "dolar") == 0);
    normalizar_clave("EURO", key, 3);
    assert(strcmp(key, "eu") == 0);
    a_minusculas(key);
    assert(strcmp(key, "eu") == 0);

    for (size_t lo = 0; lo <= 99; ++lo)
        for (size_t hi = 0; hi <= 99; ++hi)
        {
            snprintf(limit, sizeof(limit), "%zu-%zu", lo, hi);
            check(limit, 0, 0, lo <= hi, lo, hi);
        }
    puts("PASS coin range: 10000 ordered pairs and boundary/normalization checks");
    return 0;
}
