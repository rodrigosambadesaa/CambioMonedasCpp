#include "csv_io.h"
#include "csv_field_escape.h"

#include <stdexcept>

namespace
{
int csv_string_sink(void *context, const char *bytes, size_t length)
{
    static_cast<std::string *>(context)->append(bytes, length);
    return 1;
}
}

std::string csv_escape(const std::string &value)
{
    std::string escaped;
    if (!csv_escape_field(value.data(), value.size(), csv_string_sink, &escaped))
        throw std::runtime_error("No se pudo escapar campo CSV");
    return escaped;
}

void csv_row(std::ostream &output, const std::vector<std::string> &columns)
{
    if (!output)
        throw std::runtime_error("No se pudo escribir CSV");

    for (size_t i = 0; i < columns.size(); ++i)
    {
        if (i != 0)
            output.put(',');
        output << csv_escape(columns[i]);
        if (!output)
            throw std::runtime_error("No se pudo escribir campo CSV");
    }

    output.put('\n');
    if (!output)
        throw std::runtime_error("No se pudo finalizar fila CSV");
}
