#include "csv_io.h"
#include "csv_field_escape.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

typedef struct
{
    char bytes[128];
    size_t length;
    size_t calls;
    size_t fail_at;
} TestSink;

static int collect(void *context, const char *bytes, size_t length)
{
    TestSink *sink = (TestSink *)context;
    if (++sink->calls == sink->fail_at || length > sizeof(sink->bytes) - sink->length)
        return 0;
    memcpy(sink->bytes + sink->length, bytes, length);
    sink->length += length;
    return 1;
}

static void field_contract(const char *input, size_t length, const char *expected, size_t size)
{
#ifdef __cplusplus
    TestSink sink = {};
#else
    TestSink sink = {0};
#endif
    assert(csv_escape_field(input, length, collect, &sink));
    assert(sink.length == size && memcmp(sink.bytes, expected, size) == 0);

    /* Every failed write must stop emission immediately. */
    size_t calls = sink.calls;
    for (size_t i = 1; i <= calls; ++i)
    {
        sink.length = 0;
        sink.calls = 0;
        sink.fail_at = i;
        assert(!csv_escape_field(input, length, collect, &sink));
        assert(sink.calls == i);
    }
}

static void test_escape(void)
{
    const char *cases[][2] = {
        {"", ""}, {"plain", "plain"}, {"a,b", "\"a,b\""},
        {"a\"b", "\"a\"\"b\""}, {"a\rb", "\"a\rb\""}, {"a\nb", "\"a\nb\""},
        {"\",\"", "\"\"\",\"\"\""}, {"€", "€"}, {"€,\"", "\"€,\"\"\""}};
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i)
        field_contract(cases[i][0], strlen(cases[i][0]), cases[i][1], strlen(cases[i][1]));

    const char binary[] = {'a', '\0', ',', 'b'};
    const char escaped[] = {'"', 'a', '\0', ',', 'b', '"'};
    field_contract(binary, sizeof(binary), escaped, sizeof(escaped));
    assert(!csv_escape_field(NULL, 0, collect, NULL));
    assert(!csv_escape_field("", 0, NULL, NULL));
}

static const char expected_row[] = "plain,\"a,b\",\"a\"\"b\",\"a\rb\",\"a\nb\",\n";

#ifdef __cplusplus
#include <sstream>
#include <stdexcept>
#include <streambuf>

class RejectWrites : public std::streambuf
{
  protected:
    int_type overflow(int_type) override
    {
        return traits_type::eof();
    }
};

static void test_row(void)
{
    std::ostringstream output;
    csv_row(output, {"plain", "a,b", "a\"b", "a\rb", "a\nb", ""});
    assert(output.str() == expected_row);
    std::ostringstream empty;
    csv_row(empty, {});
    assert(empty.str() == "\n");
    assert(csv_escape(std::string("a\0,b", 4)) == std::string("\"a\0,b\"", 6));

    std::ostringstream failed;
    failed.setstate(std::ios::badbit);
    bool rejected = false;
    try
    {
        csv_row(failed, {"field"});
    }
    catch (const std::runtime_error &)
    {
        rejected = true;
    }
    assert(rejected);

    RejectWrites buffer;
    std::ostream broken(&buffer);
    rejected = false;
    try
    {
        csv_row(broken, {"field"});
    }
    catch (const std::runtime_error &)
    {
        rejected = true;
    }
    assert(rejected);
}
#else
static void test_row(void)
{
    FILE *file = tmpfile();
    assert(file);
    const char *columns[] = {"plain", "a,b", "a\"b", "a\rb", "a\nb", ""};
    const char *invalid[] = {"valid", NULL};
    assert(!csv_write_row(file, invalid, 2));
    assert(ftell(file) == 0);
    assert(!csv_write_row(NULL, columns, 6));
    assert(!csv_write_row(file, NULL, 0));
    assert(csv_write_row(file, columns, 6));
    assert(csv_write_row(file, columns, 0));
    assert(fflush(file) == 0);
    rewind(file);
    char bytes[128] = {0};
    assert(fread(bytes, 1, sizeof(bytes), file) == sizeof(expected_row));
    assert(memcmp(bytes, expected_row, sizeof(expected_row) - 1) == 0);
    assert(bytes[sizeof(expected_row) - 1] == '\n');
    assert(fclose(file) == 0);
}
#endif

int main(void)
{
    test_escape();
    test_row();
    puts("CSV field and row contracts passed.");
    return 0;
}
