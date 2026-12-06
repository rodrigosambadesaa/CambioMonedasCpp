#ifndef STOCK_TEXT_READER_H
#define STOCK_TEXT_READER_H

#include "bigint.h"
#include <stdio.h>
#include <string.h>

/* Same persisted-token limit as the original C++ stock line reader.
 * A 4096-digit integer remains a single number. Reject larger fields rather
 * than silently splitting them into additional denominations or quantities. */
#define STOCK_TEXT_MAX 4096
#define STOCK_TEXT_MAX_DENOMINATIONS 64

static inline int stock_text_space(int c)
{
    return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\v' || c == '\f';
}

static inline int stock_text_digits(const char *text)
{
    if (!text || !*text)
        return 0;
    for (const char *p = text; *p; ++p)
        if (*p < '0' || *p > '9')
            return 0;
    return 1;
}

/* 1 = complete token, 0 = clean EOF, -1 = invalid or read failure.
 * Never return a truncated prefix as a token. On error the caller closes the stream. */
static inline int stock_read_token(FILE *file, char token[STOCK_TEXT_MAX + 1])
{
    int c;
    do
    {
        c = fgetc(file);
    } while (c != EOF && stock_text_space(c));
    if (c == EOF)
        return ferror(file) ? -1 : 0;

    size_t used = 0;
    do
    {
        if (c == 0 || used >= STOCK_TEXT_MAX)
            return -1;
        token[used++] = (char)c;
        c = fgetc(file);
    } while (c != EOF && !stock_text_space(c));

    if (ferror(file))
        return -1;
    token[used] = '\0';
    return 1;
}

/* Preserve line endings while enforcing the same payload bound. */
static inline int stock_read_line(FILE *file, char line[STOCK_TEXT_MAX + 3])
{
    size_t used = 0;
    int c;
    while ((c = fgetc(file)) != EOF)
    {
        if (c == 0 || used >= STOCK_TEXT_MAX + 2)
            return -1;
        line[used++] = (char)c;
        if (c == '\n')
            break;
    }
    if (ferror(file))
        return -1;
    if (!used)
        return 0;
    line[used] = '\0';
    size_t payload = used;
    if (payload && line[payload - 1] == '\n')
        --payload;
    if (payload && line[payload - 1] == '\r')
        --payload;
    return payload <= STOCK_TEXT_MAX ? 1 : -1;
}

/* Construct and validate a complete replacement before publishing it.
 * The caller retains its previous array on any read or allocation error. */
static inline int stock_read_currency(FILE *file, const char *name, int legacy_zero,
                                      BigIntArray *result)
{
    char token[STOCK_TEXT_MAX + 1];
#ifdef __cplusplus
    BigIntArray staged{};
#else
    BigIntArray staged = {0};
#endif
    int selected = 0, status;
    while ((status = stock_read_token(file, token)) == 1)
    {
        if (!selected)
        {
            selected = strcmp(token, name) == 0;
            continue;
        }

        if (legacy_zero && strcmp(token, "-1") == 0)
            strcpy(token, "0");
        if (!stock_text_digits(token))
            break;
        size_t index = staged.len;
        if (index >= STOCK_TEXT_MAX_DENOMINATIONS ||
            !bigint_array_resize(&staged, index + 1) ||
            !bigint_init(&staged.items[index], token))
        {
            bigint_array_free(&staged);
            return 0;
        }
    }
    if (status < 0 || !selected || staged.len == 0)
    {
        bigint_array_free(&staged);
        return 0;
    }
    bigint_array_free(result);
    *result = staged;
    return 1;
}

#endif
