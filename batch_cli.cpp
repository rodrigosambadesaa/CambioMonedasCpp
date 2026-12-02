#include "batch_cli.h"
#include "csv_io.h"
#include "logger.h"
#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <system_error>

namespace fs = std::filesystem;
namespace {
bool numeric(const std::string &s) {
    return !s.empty() && std::all_of(s.begin(), s.end(),
        [](unsigned char c) { return c >= '0' && c <= '9'; });
}

std::string lowercase(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(),
        [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}
}

std::string trim(std::string input) {
    const auto start = input.find_first_not_of(" \r\n\t");
    if (start == std::string::npos) return "";
    const auto end = input.find_last_not_of(" \r\n\t");
    return input.substr(start, end - start + 1);
}

std::vector<std::string> split(const std::string &line, char delim) {
    std::vector<std::string> result;
    std::istringstream stream(line);
    std::string item;
    while (std::getline(stream, item, delim)) result.push_back(trim(item));
    return result;
}

bool nonnegative_size(const std::string &s, size_t &value) {
    if (!numeric(s)) return false;
    try {
        size_t used = 0;
        unsigned long long n = std::stoull(s, &used);
        if (used != s.size() || n > std::numeric_limits<size_t>::max()) return false;
        value = static_cast<size_t>(n);
        return true;
    } catch (...) { return false; }
}

void process_batch(std::istream &in, std::ostream &out, std::ostream *log,
                   bool english, const BatchBlocks &denoms, const BatchBlocks &stocks,
                   const BatchOperations &operations) {
    csv_row(out, english ? std::vector<std::string>{"mode","currency","amount","result","note"}
                        : std::vector<std::string>{"modo","moneda","monto","resultado","nota"});
    std::string line;
    size_t line_number = 0;
    while (std::getline(in, line)) {
        ++line_number;
        auto row = split(line, ',');
        if (row.empty() || trim(line).empty()) continue;
        if (line_number == 1 && (lowercase(row[0]) == "mode" || lowercase(row[0]) == "modo")) continue;
        auto field = [&](size_t index, const std::string &fallback) {
            return index < row.size() ? row[index] : fallback;
        };
        std::string mode = lowercase(field(0, "a")), key = operations.currency(field(1, ""));
        if (mode.empty()) mode = "a";
        std::string amount = field(2, "0");
        if (!numeric(amount)) {
            csv_row(out, {"", "", amount, "ERROR", english ? "invalid amount" : "monto invalido"});
            logger_write(log, "invalid amount at line " + std::to_string(line_number));
            continue;
        }
        if (mode != "a" && mode != "b" && mode != "c") {
            csv_row(out, {"", "", amount, "ERROR", english ? "invalid mode" : "modo invalido"});
            logger_write(log, "invalid mode at line " + std::to_string(line_number));
            continue;
        }
        if (!operations.valid(key, denoms, stocks)) {
            csv_row(out, {"", "", amount, "ERROR", english ? "currency not found" : "moneda no encontrada"});
            logger_write(log, "currency not found: " + key);
            continue;
        }
        std::optional<size_t> min, max;
        std::string range = field(3, "");
        if (!range.empty()) {
            size_t dash = range.find('-'), value = 0;
            bool exact = range[0] == '=';
            if (exact && dash != std::string::npos) {
                csv_row(out, {"", key, amount, "ERROR", english ? "invalid range" : "rango invalido"});
                continue;
            }
            std::string first = range.substr(0, dash);
            if (exact) first.erase(first.begin());
            if (!nonnegative_size(first, value)) {
                csv_row(out, {"", key, amount, "ERROR", english ? "invalid range" : "rango invalido"});
                continue;
            }
            if (dash != std::string::npos) {
                size_t upper = 0;
                if (!nonnegative_size(range.substr(dash + 1), upper) || value > upper) {
                    csv_row(out, {"", key, amount, "ERROR", english ? "invalid range" : "rango invalido"});
                    continue;
                }
                min = value; max = upper;
            } else {
                max = value;
                if (range[0] == '=') min = value;
            }
        }
        auto result = operations.calculate(amount, key, mode == "b" || mode == "c", min, max, denoms, stocks);
        if (!result) {
            csv_row(out, {"", key, amount, "NO", english ? "no solution" : "sin solucion"});
            continue;
        }
        std::string details;
        for (size_t i = 0; i < result->pieces.size() && i < 8; ++i)
            details += denoms.at(key)[i] + ":" + result->pieces[i] + ";";
        csv_row(out, {"", key, amount, "OK total=" + result->total, details});
    }
    if (in.bad()) throw std::runtime_error("No se pudo completar lectura CSV");
    if (!out) throw std::runtime_error("No se pudo completar salida CSV");
}

void batch_process_files(const std::optional<std::string> &input,
                         const std::optional<std::string> &outputPath,
                         const std::optional<std::string> &logPath, bool english,
                         const BatchBlocks &denoms, const BatchBlocks &stocks,
                         const BatchOperations &operations)
{
    std::unique_ptr<std::ifstream> in;
    std::unique_ptr<std::ofstream> out, log;
    auto sameBatchFile=[](const std::string &a,const std::string &b) {
        std::error_code error;
        auto left=fs::absolute(a,error).lexically_normal();
        if(error) return false;
        auto right=fs::absolute(b,error).lexically_normal();
        if(error) return false;
        if(left==right) return true;
        return fs::equivalent(a,b,error);
    };
    auto touchesProtectedData=[&](const std::optional<std::string> &path) {
        if(!path) return false;
        for(const auto &protectedFile: {
            "stock.txt", "monedas.txt", "historial.txt", "stock.txt.lock"
        }) if(sameBatchFile(*path, protectedFile)) return true;
        return false;
    };
    if(touchesProtectedData(outputPath) ||
       touchesProtectedData(logPath) ||
       (input && outputPath && sameBatchFile(*input,*outputPath)) ||
       (input && logPath && sameBatchFile(*input,*logPath)) ||
       (outputPath && logPath && sameBatchFile(*outputPath,*logPath)))
        throw std::invalid_argument(
            "Entrada, salida o registro CSV usan una ruta protegida o compartida.");
    if (input) {
        in = std::make_unique<std::ifstream>(*input);
        if (!*in) throw std::runtime_error("No se pudo leer " + *input);
    }
    if (auto path = outputPath) {
        if (input) {
            std::error_code error;
            if (fs::equivalent(*input, *path, error))
                throw std::invalid_argument(
                    "Entrada y salida CSV apuntan al mismo archivo; no se sobrescribe.");
        }
        out = std::make_unique<std::ofstream>(*path);
        if (!*out) throw std::runtime_error("No se pudo escribir " + *path);
    }
    if (auto path = logPath) {
        log = std::make_unique<std::ofstream>(*path, std::ios::app);
        if (!*log) throw std::runtime_error("No se pudo escribir log");
    }
    process_batch(in ? static_cast<std::istream&>(*in) : std::cin,
                  out ? static_cast<std::ostream&>(*out) : std::cout, log.get(),
                  english, denoms, stocks, operations);
    if (out) {
        out->flush();
        if (!*out) throw std::runtime_error("No se pudo completar salida CSV");
    }
}
