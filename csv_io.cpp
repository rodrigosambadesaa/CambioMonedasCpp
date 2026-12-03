#include "csv_io.h"

#include <stdexcept>

std::string csv_escape(const std::string &value)
{
    if (value.find_first_of(",\"\r\n") == std::string::npos)
        return value;

    std::string escaped = "\"";
    for (char c : value)
    {
        if (c == '"')
            escaped += '"';
        escaped += c;
    }
    escaped += '"';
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
