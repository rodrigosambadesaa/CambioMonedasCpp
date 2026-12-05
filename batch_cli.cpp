#include "batch_cli.h"
#include "csv_io.h"
#include "logger.h"
#include <algorithm>
#include <cctype>
#include <chrono>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <fcntl.h>
#include <io.h>
#include <cstdio>
#endif
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <system_error>

namespace fs = std::filesystem;
namespace
{
bool numeric(const std::string &s)
{
    return !s.empty() &&
           std::all_of(s.begin(), s.end(), [](unsigned char c) { return c >= '0' && c <= '9'; });
}

std::string lowercase(std::string s)
{
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}
} // namespace

std::string trim(std::string input)
{
    const auto start = input.find_first_not_of(" \r\n\t");
    if (start == std::string::npos)
        return "";
    const auto end = input.find_last_not_of(" \r\n\t");
    return input.substr(start, end - start + 1);
}

std::vector<std::string> split(const std::string &line, char delim)
{
    std::vector<std::string> result;
    std::istringstream stream(line);
    std::string item;
    while (std::getline(stream, item, delim))
        result.push_back(trim(item));
    return result;
}

bool nonnegative_size(const std::string &s, size_t &value)
{
    if (!numeric(s))
        return false;
    try
    {
        size_t used = 0;
        unsigned long long n = std::stoull(s, &used);
        if (used != s.size() || n >= std::numeric_limits<size_t>::max())
            return false;
        value = static_cast<size_t>(n);
        return true;
    }
    catch (...)
    {
        return false;
    }
}

namespace
{
// Preserve trailing empty fields. std::getline on a stringstream discards
// the last empty field, making an explicit empty amount appear omitted.
bool parse_batch_fields(std::string line, std::vector<std::string> &fields)
{
    if (!line.empty() && line.back() == '\r')
        line.pop_back();
    for (unsigned char c : line)
        if (c < 32 && c != '\t')
            return false;

    size_t start = 0;
    for (;;)
    {
        if (fields.size() == 4)
            return false;
        const size_t comma = line.find(',', start);
        fields.push_back(trim(
            line.substr(start, comma == std::string::npos ? std::string::npos : comma - start)));
        if (comma == std::string::npos)
            return true;
        start = comma + 1;
    }
}

struct CoinRange
{
    std::optional<size_t> minimum, maximum;
};

bool parse_coin_range(const std::string &text, CoinRange &range)
{
    if (text.empty())
        return true;
    const bool exact = text.front() == '=';
    const size_t dash = text.find('-');
    size_t lower = 0, upper = 0;
    if (exact)
    {
        if (dash != std::string::npos || !nonnegative_size(text.substr(1), lower))
            return false;
        range.minimum = range.maximum = lower;
    }
    else if (dash == std::string::npos)
    {
        if (!nonnegative_size(text, upper))
            return false;
        range.maximum = upper;
    }
    else
    {
        if (!nonnegative_size(text.substr(0, dash), lower) ||
            !nonnegative_size(text.substr(dash + 1), upper) || lower > upper)
            return false;
        range.minimum = lower;
        range.maximum = upper;
    }
    return true;
}

void reject_row(std::ostream &out, std::ostream *log, size_t line, const std::string &amount,
                const char *note, const char *diagnostic)
{
    csv_row(out, {"", "", amount, "ERROR", note});
    logger_write(log, std::string(diagnostic) + " at line " + std::to_string(line));
}
} // namespace

void process_batch(std::istream &in, std::ostream &out, std::ostream *log, bool english,
                   const BatchBlocks &denoms, const BatchBlocks &stocks,
                   const BatchOperations &operations)
{
    csv_row(out, english
                     ? std::vector<std::string>{"mode", "currency", "amount", "result", "note"}
                     : std::vector<std::string>{"modo", "moneda", "monto", "resultado", "nota"});
    std::string line;
    size_t line_number = 0;
    while (std::getline(in, line))
    {
        ++line_number;
        std::vector<std::string> row;
        if (!parse_batch_fields(line, row))
        {
            reject_row(out, log, line_number, "", english ? "invalid row" : "fila invalida",
                       "invalid CSV row");
            continue;
        }
        if (row.size() == 1 && row[0].empty())
            continue;
        if (line_number == 1 && (lowercase(row[0]) == "mode" || lowercase(row[0]) == "modo"))
            continue;

        auto field = [&](size_t index, const std::string &fallback)
        { return index < row.size() ? row[index] : fallback; };
        std::string mode = lowercase(field(0, "a"));
        if (mode.empty())
            mode = "a";
        const std::string amount = field(2, "0");
        if (mode != "a" && mode != "b" && mode != "c")
        {
            reject_row(out, log, line_number, amount, english ? "invalid mode" : "modo invalido",
                       "invalid mode");
            continue;
        }
        CoinRange range;
        if (!parse_coin_range(field(3, ""), range))
        {
            reject_row(out, log, line_number, amount, english ? "invalid range" : "rango invalido",
                       "invalid range");
            continue;
        }
        if (!numeric(amount))
        {
            reject_row(out, log, line_number, amount, english ? "invalid amount" : "monto invalido",
                       "invalid amount");
            continue;
        }
        const std::string key = operations.currency(field(1, ""));
        if (!operations.valid(key, denoms, stocks))
        {
            reject_row(out, log, line_number, amount,
                       english ? "currency not found" : "moneda no encontrada",
                       "currency not found");
            continue;
        }

        const auto result = operations.calculate(amount, key, mode != "a", range.minimum,
                                                 range.maximum, denoms, stocks);
        if (!result)
        {
            csv_row(out, {"", key, amount, "NO", english ? "no solution" : "sin solucion"});
            logger_write(log, "no solution at line " + std::to_string(line_number));
            continue;
        }
        std::string details;
        const auto &values = denoms.at(key);
        if (result->pieces.size() != values.size())
            throw std::runtime_error("Solucion con longitud invalida");
        for (size_t i = 0; i < result->pieces.size() && i < 8; ++i)
            details += values[i] + ":" + result->pieces[i] + ";";
        csv_row(out, {"", key, amount, "OK total=" + result->total, details});
        logger_write(log, "OK at line " + std::to_string(line_number));
    }
    if (in.bad() || (in.fail() && !in.eof()))
        throw std::runtime_error("No se pudo completar lectura CSV");
    out.flush();
    if (!out)
        throw std::runtime_error("No se pudo completar salida CSV");
}

namespace
{
// Publish a complete CSV beside its destination only after all processing
// and diagnostic writes have succeeded. Never follow a destination link.
// The CRT text mode may swallow Ctrl-Z or translate CRLF before parsing.
// Restore caller-owned stdin on every return and exception.
class BinaryBatchInput
{
#ifdef _WIN32
    int previous_ = -1;
#endif
  public:
    explicit BinaryBatchInput(bool use_stdin)
    {
#ifdef _WIN32
        if (use_stdin)
        {
            previous_ = _setmode(_fileno(stdin), _O_BINARY);
            if (previous_ == -1)
                throw std::runtime_error("No se pudo configurar entrada CSV binaria");
        }
#else
        (void)use_stdin;
#endif
    }

    BinaryBatchInput(const BinaryBatchInput &) = delete;
    BinaryBatchInput &operator=(const BinaryBatchInput &) = delete;

    ~BinaryBatchInput()
    {
#ifdef _WIN32
        if (previous_ != -1)
            (void)_setmode(_fileno(stdin), previous_);
#endif
    }
};

class StagedBatchOutput
{
    fs::path target_, directory_, staged_;

  public:
    explicit StagedBatchOutput(const std::string &destination)
        : target_(fs::absolute(destination).lexically_normal())
    {
        if (destination.empty())
            throw std::invalid_argument("Destino CSV vacio");
        validate_target();
        for (unsigned attempt = 0; attempt < 32; ++attempt)
        {
            const auto nonce = std::chrono::steady_clock::now().time_since_epoch().count();
            auto candidate = target_.parent_path() / (".progvoraz-batch-" + std::to_string(nonce) +
                                                      "-" + std::to_string(attempt));
            std::error_code error;
            if (fs::create_directory(candidate, error))
            {
                directory_ = std::move(candidate);
                break;
            }
            if (error && error != std::errc::file_exists)
                throw fs::filesystem_error("No se pudo crear temporal CSV", candidate, error);
        }
        if (directory_.empty())
            throw std::runtime_error("No se pudo crear temporal CSV unico");
        try
        {
            staged_ = directory_ / "content";
        }
        catch (...)
        {
            cleanup();
            throw;
        }
    }

    StagedBatchOutput(const StagedBatchOutput &) = delete;
    StagedBatchOutput &operator=(const StagedBatchOutput &) = delete;
    ~StagedBatchOutput()
    {
        cleanup();
    }

    const fs::path &path() const
    {
        return staged_;
    }

    void publish()
    {
        validate_target();
#ifdef _WIN32
        if (!MoveFileExW(staged_.c_str(), target_.c_str(),
                         MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
            throw std::system_error(static_cast<int>(GetLastError()), std::system_category(),
                                    "No se pudo publicar CSV");
#else
        fs::rename(staged_, target_);
#endif
    }

  private:
    void validate_target() const
    {
        std::error_code error;
        const auto status = fs::symlink_status(target_, error);
        if (error && error != std::errc::no_such_file_or_directory)
            throw fs::filesystem_error("No se pudo validar destino CSV", target_, error);
        if (fs::exists(status) && !fs::is_regular_file(status))
            throw std::invalid_argument("Destino CSV no es un archivo regular");
    }

    void cleanup() noexcept
    {
        if (!directory_.empty())
        {
            std::error_code ignored;
            fs::remove_all(directory_, ignored);
        }
    }
};
} // namespace

void batch_process_files(const std::optional<std::string> &input,
                         const std::optional<std::string> &outputPath,
                         const std::optional<std::string> &logPath, bool english,
                         const BatchBlocks &denoms, const BatchBlocks &stocks,
                         const BatchOperations &operations)
{
    std::unique_ptr<StagedBatchOutput> staged;
    std::unique_ptr<std::ifstream> in;
    std::unique_ptr<std::ofstream> out, log;
    auto sameBatchFile = [](const std::string &a, const std::string &b)
    {
        std::error_code error;
        auto left = fs::absolute(a, error).lexically_normal();
        if (error)
            return false;
        auto right = fs::absolute(b, error).lexically_normal();
        if (error)
            return false;
        if (left == right)
            return true;
        return fs::equivalent(a, b, error);
    };
    auto touchesProtectedData = [&](const std::optional<std::string> &path)
    {
        if (!path)
            return false;
        for (const auto &protectedFile :
             {"stock.txt", "monedas.txt", "historial.txt", "stock.txt.lock"})
            if (sameBatchFile(*path, protectedFile))
                return true;
        return false;
    };
    if (touchesProtectedData(outputPath) || touchesProtectedData(logPath) ||
        (input && outputPath && sameBatchFile(*input, *outputPath)) ||
        (input && logPath && sameBatchFile(*input, *logPath)) ||
        (outputPath && logPath && sameBatchFile(*outputPath, *logPath)))
        throw std::invalid_argument(
            "Entrada, salida o registro CSV usan una ruta protegida o compartida.");
    if (input)
    {
        in = std::make_unique<std::ifstream>(*input, std::ios::binary);
        if (!*in)
            throw std::runtime_error("No se pudo leer " + *input);
    }
    // Open the optional log before truncating a caller-owned output file.
    // A bad log path must not destroy an existing successful CSV export.
    if (auto path = logPath)
    {
        log = std::make_unique<std::ofstream>(*path, std::ios::app);
        if (!*log)
            throw std::runtime_error("No se pudo escribir log");
    }
    if (auto path = outputPath)
    {
        if (input)
        {
            std::error_code error;
            if (fs::equivalent(*input, *path, error))
                throw std::invalid_argument(
                    "Entrada y salida CSV apuntan al mismo archivo; no se sobrescribe.");
        }
        staged = std::make_unique<StagedBatchOutput>(*path);
        out = std::make_unique<std::ofstream>(staged->path());
        if (!*out)
            throw std::runtime_error("No se pudo escribir " + *path);
    }
    BinaryBatchInput binary_input(!in);
    process_batch(in ? static_cast<std::istream &>(*in) : std::cin,
                  out ? static_cast<std::ostream &>(*out) : std::cout, log.get(), english, denoms,
                  stocks, operations);
    // Explicit close observes errors that the stream destructor cannot report.
    if (out)
    {
        out->close();
        if (!*out)
            throw std::runtime_error("No se pudo cerrar salida CSV");
    }
    if (log)
    {
        log->close();
        if (!*log)
            throw std::runtime_error("No se pudo cerrar log CSV");
    }
    if (staged)
    {
        // Recheck identity just before publication. Atomic rename also
        // cannot truncate the inode behind a newly introduced hardlink.
        if (touchesProtectedData(outputPath) || (input && sameBatchFile(*input, *outputPath)) ||
            (logPath && sameBatchFile(*logPath, *outputPath)))
            throw std::invalid_argument("Destino CSV cambio durante el procesamiento");
        staged->publish();
    }
}
