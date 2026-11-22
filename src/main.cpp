#include <algorithm>
#include <array>
#include <charconv>
#include <cstddef>
#include <fstream>
#include <iostream>
#include <string>
#include <string_view>
#include <unordered_set>

namespace {

constexpr std::string_view header = "record_id,condition,reaction_ms,correct";
constexpr std::string_view utf8_bom = "\xef\xbb\xbf";
constexpr int min_reaction_ms = 100;
constexpr int max_reaction_ms = 3000;
constexpr int invalid_records = 1;
constexpr int input_error = 2;

void remove_carriage_return(std::string& line)
{
    if (!line.empty() && line.back() == '\r') {
        line.pop_back();
    }
}

bool split_fields(std::string_view line, std::array<std::string_view, 4>& fields)
{
    for (std::size_t index = 0; index + 1 < fields.size(); ++index) {
        const auto comma = line.find(',');
        if (comma == std::string_view::npos) {
            return false;
        }
        fields[index] = line.substr(0, comma);
        line.remove_prefix(comma + 1);
    }
    fields.back() = line;
    return line.find(',') == std::string_view::npos;
}

bool valid_record_id(std::string_view id)
{
    return !id.empty() && std::all_of(id.begin(), id.end(), [](char ch) {
        return (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z')
            || (ch >= '0' && ch <= '9') || ch == '-' || ch == '_';
    });
}

int validate(std::istream& input, std::ostream& report, std::ostream& errors)
{
    std::string line;
    if (!std::getline(input, line)) {
        errors << "Cannot read CSV header.\n";
        return input_error;
    }
    remove_carriage_return(line);
    if (line.compare(0, utf8_bom.size(), utf8_bom) == 0) {
        line.erase(0, utf8_bom.size());
    }
    if (line != header) {
        errors << "Invalid CSV header. Expected: " << header << '\n';
        return input_error;
    }

    std::unordered_set<std::string> ids;
    std::size_t line_number = 1;
    std::size_t invalid_rows = 0;
    std::size_t issues = 0;
    while (std::getline(input, line)) {
        ++line_number;
        remove_carriage_return(line);
        const auto previous_issues = issues;
        const auto flag = [&](std::string_view message) {
            report << "Line " << line_number << ": " << message << '\n';
            ++issues;
        };

        std::array<std::string_view, 4> fields{};
        if (!split_fields(line, fields)) {
            flag("expected exactly 4 comma-separated fields");
        } else {
            const auto [id, condition, reaction, correct] = fields;
            if (id.empty()) {
                flag("record_id is missing");
            } else if (!valid_record_id(id)) {
                flag("record_id must contain only letters, digits, '-' or '_'");
            } else if (!ids.emplace(id).second) {
                flag("duplicate record_id");
            }

            if (condition.empty()) {
                flag("condition is missing");
            } else if (condition != "control" && condition != "treatment") {
                flag("condition must be control or treatment");
            }

            if (reaction.empty()) {
                flag("reaction_ms is missing");
            } else {
                int milliseconds = 0;
                const auto end = reaction.data() + reaction.size();
                const auto parsed = std::from_chars(reaction.data(), end, milliseconds);
                if (parsed.ec != std::errc{} || parsed.ptr != end) {
                    flag("reaction_ms must be an integer");
                } else if (milliseconds < min_reaction_ms || milliseconds > max_reaction_ms) {
                    flag("reaction_ms must be between 100 and 3000");
                }
            }

            if (correct.empty()) {
                flag("correct is missing");
            } else if (correct != "0" && correct != "1") {
                flag("correct must be 0 or 1");
            }
        }

        if (issues != previous_issues) {
            ++invalid_rows;
        }
    }

    if (input.bad() || !input.eof()) {
        errors << "Could not finish reading CSV input.\n";
        return input_error;
    }
    if (line_number == 1) {
        errors << "CSV input contains no data rows.\n";
        return input_error;
    }

    const auto rows = line_number - 1;
    report << "Rows: " << rows << " | Valid: " << rows - invalid_rows
           << " | Invalid: " << invalid_rows << " | Issues: " << issues << '\n';
    return invalid_rows > 0 ? invalid_records : 0;
}

}  // namespace

int main(int argc, char* argv[])
{
    if (argc == 2 && std::string_view{argv[1]} == "--help") {
        std::cout << "Usage: trialcheck <trials.csv>\n";
        return 0;
    }
    if (argc != 2) {
        std::cerr << "Usage: trialcheck <trials.csv>\n";
        return input_error;
    }

    std::ifstream input{argv[1], std::ios::binary};
    if (!input) {
        std::cerr << "Cannot open input file: " << argv[1] << '\n';
        return input_error;
    }
    return validate(input, std::cout, std::cerr);
}
