#ifndef BATCH_CLI_H
#define BATCH_CLI_H

#include <cstddef>
#include <functional>
#include <iosfwd>
#include <map>
#include <optional>
#include <string>
#include <vector>

using BatchBlocks = std::map<std::string, std::vector<std::string>>;

struct Outcome
{
    std::vector<std::string> pieces;
    std::string total;
};

// Reuse the same currency validation and exact solver as the interactive CLI.
struct BatchOperations
{
    std::function<std::string(std::string)> currency;
    std::function<bool(const std::string &, const BatchBlocks &, const BatchBlocks &)> valid;
    std::function<std::optional<Outcome>(const std::string &, const std::string &, bool,
                                         std::optional<size_t>, std::optional<size_t>,
                                         const BatchBlocks &, const BatchBlocks &)>
        calculate;
};

std::string trim(std::string input);
std::vector<std::string> split(const std::string &line, char delim);
bool nonnegative_size(const std::string &s, size_t &value);

// Process CSV from files, standard streams or HTTP without mutating inventory.
void process_batch(std::istream &in, std::ostream &out, std::ostream *log, bool english,
                   const BatchBlocks &denoms, const BatchBlocks &stocks,
                   const BatchOperations &operations);

// Validate all paths before opening any output, then run the common processor.
void batch_process_files(const std::optional<std::string> &input,
                         const std::optional<std::string> &outputPath,
                         const std::optional<std::string> &logPath, bool english,
                         const BatchBlocks &denoms, const BatchBlocks &stocks,
                         const BatchOperations &operations);

#endif
