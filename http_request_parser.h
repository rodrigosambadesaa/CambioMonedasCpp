#ifndef HTTP_REQUEST_PARSER_H
#define HTTP_REQUEST_PARSER_H

#include <stddef.h>
#include <string.h>

/* Parse the exact header bytes, without accepting folded fields, embedded
 * NULs, whitespace before a colon or ambiguous message framing.
 * Both native servers use this contract; body size limits remain configurable. */
typedef struct
{
    char method[32];
    char path[512];
    size_t content_length;
    int has_content_length;
} HttpRequestHeader;

static int http_token_char(unsigned char c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
           (c != 0 && strchr("!#$%&'*+-.^_\x60|~", c) != NULL);
}

static int http_field_equal(const char *text, size_t length, const char *name)
{
    if (length != strlen(name))
        return 0;
    for (size_t i = 0; i < length; ++i)
    {
        unsigned char c = (unsigned char)text[i];
        if (c >= 'A' && c <= 'Z')
            c = (unsigned char)(c + 'a' - 'A');
        if (c != (unsigned char)name[i])
            return 0;
    }
    return 1;
}

static const char *http_line_end(const char *start, const char *end)
{
    for (const char *p = start; p < end; ++p)
    {
        if (*p == '\r')
            return p + 1 < end && p[1] == '\n' ? p : NULL;
        if (*p == '\n' || *p == '\0')
            return NULL;
    }
    return NULL;
}

static int http_parse_request_line(const char *line, const char *end, HttpRequestHeader *request)
{
    const char *first = (const char *)memchr(line, ' ', (size_t)(end - line));
    if (!first || first == line || (size_t)(first - line) >= sizeof(request->method))
        return 0;
    for (const char *p = line; p < first; ++p)
        if (!http_token_char((unsigned char)*p))
            return 0;

    const char *target = first + 1;
    const char *second = (const char *)memchr(target, ' ', (size_t)(end - target));
    if (!second || target == second || *target != '/' ||
        (size_t)(second - target) >= sizeof(request->path))
        return 0;
    for (const char *p = target; p < second; ++p)
    {
        unsigned char c = (unsigned char)*p;
        if (c <= 32 || c >= 127)
            return 0;
    }
    const char *version = second + 1;
    if (end - version != 8 ||
        (memcmp(version, "HTTP/1.1", 8) != 0 && memcmp(version, "HTTP/1.0", 8) != 0))
        return 0;
    memcpy(request->method, line, (size_t)(first - line));
    memcpy(request->path, target, (size_t)(second - target));
    return 1;
}

/* Return 400 for malformed/ambiguous framing, 413 for a valid excessive
 * length, 411 for a batch without a length, and 0 for valid framing.
 * Parse every field before reporting a size error, including duplicates. */
static int http_parse_request(const char *bytes, size_t length, size_t max_body,
                              HttpRequestHeader *request)
{
    if (!bytes || !request || length < 4)
        return 400;
    memset(request, 0, sizeof(*request));
    const char *end = bytes + length;
    const char *line = http_line_end(bytes, end);
    if (!line || !http_parse_request_line(bytes, line, request))
        return 400;
    const char *cursor = line + 2;
    int excessive = 0;
    for (;;)
    {
        line = http_line_end(cursor, end);
        if (!line)
            return 400;
        if (line == cursor)
        {
            if (line + 2 != end)
                return 400;
            break;
        }
        const char *colon = (const char *)memchr(cursor, ':', (size_t)(line - cursor));
        if (!colon || colon == cursor)
            return 400;
        for (const char *p = cursor; p < colon; ++p)
            if (!http_token_char((unsigned char)*p))
                return 400;
        for (const char *p = colon + 1; p < line; ++p)
        {
            unsigned char c = (unsigned char)*p;
            if ((c < 32 && c != '\t') || c == 127)
                return 400;
        }
        size_t name_length = (size_t)(colon - cursor);
        if (http_field_equal(cursor, name_length, "transfer-encoding"))
            return 400;
        if (http_field_equal(cursor, name_length, "content-length"))
        {
            if (request->has_content_length)
                return 400;
            request->has_content_length = 1;
            const char *p = colon + 1;
            while (p < line && (*p == ' ' || *p == '\t'))
                ++p;
            if (p == line || *p < '0' || *p > '9')
                return 400;
            size_t value = 0;
            while (p < line && *p >= '0' && *p <= '9')
            {
                size_t digit = (size_t)(*p++ - '0');
                if (digit > max_body || value > (max_body - digit) / 10)
                    excessive = 1;
                if (!excessive)
                    value = value * 10 + digit;
            }
            while (p < line && (*p == ' ' || *p == '\t'))
                ++p;
            if (p != line)
                return 400;
            request->content_length = value;
        }
        cursor = line + 2;
    }
    if (excessive)
        return 413;
    if (!request->has_content_length && strcmp(request->method, "POST") == 0 &&
        strcmp(request->path, "/batch") == 0)
        return 411;
    return 0;
}

#endif
