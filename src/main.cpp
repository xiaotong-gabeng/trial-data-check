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
constexpr std::string_view shape_header =
    "trial,condition,fixation_ms,expected_key,response_key,reaction_ms,outcome,correct,valid_for_rt";
constexpr std::string_view rotation_header =
    "trial,condition,angle_deg,rotation_deg,reference_deg,shape_id,fixation_ms,expected_key,"
    "response_key,reaction_ms,outcome,correct,valid_for_rt";
constexpr std::string_view balanced_header =
    "trial,condition,angle_deg,rotation_deg,reference_deg,shape_id,fixation_ms,expected_key,"
    "response_key,reaction_ms,outcome,correct,valid_for_rt,key_mapping";
using Fields = std::array<std::string_view, 14>;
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

bool split_fields(std::string_view line, Fields& fields, std::size_t count)
{
    for (std::size_t index = 0; index + 1 < count; ++index) {
        const auto comma = line.find(',');
        if (comma == std::string_view::npos) {
            return false;
        }
        fields[index] = line.substr(0, comma);
        line.remove_prefix(comma + 1);
    }
    fields[count - 1] = line;
    return line.find(',') == std::string_view::npos;
}

bool valid_record_id(std::string_view id)
{
    return !id.empty() && std::all_of(id.begin(), id.end(), [](char ch) {
        return (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z')
            || (ch >= '0' && ch <= '9') || ch == '-' || ch == '_';
    });
}

bool parse_int(std::string_view field, int& result)
{
    if (field.empty()) {
        return false;
    }
    const auto end = field.data() + field.size();
    const auto parsed = std::from_chars(field.data(), end, result);
    return parsed.ec == std::errc{} && parsed.ptr == end;
}

// Browser exports round to tenths of a millisecond. Keep the threshold comparisons exact.
bool parse_latency(std::string_view field, int& tenths)
{
    const auto dot = field.find('.');
    const auto whole = field.substr(0, dot);
    int milliseconds = 0;
    if (whole.empty() || whole.front() == '-' || !parse_int(whole, milliseconds) || milliseconds > 3500) {
        return false;
    }
    tenths = milliseconds * 10;
    if (dot != std::string_view::npos) {
        const auto fraction = field.substr(dot + 1);
        if (fraction.size() != 1 || fraction.front() < '0' || fraction.front() > '9') {
            return false;
        }
        tenths += fraction.front() - '0';
    }
    return true;
}

template <class Flag>
void validate_legacy(const Fields& fields, std::unordered_set<std::string>& ids, Flag flag)
{
    const auto [id, condition, reaction, correct] = std::array{fields[0], fields[1], fields[2], fields[3]};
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

template <class Flag>
void validate_rotation(const Fields& fields, Flag flag)
{
    int angle = 0;
    int rotation = 0;
    int reference = 0;
    int shape = 0;
    const bool angle_ok = parse_int(fields[2], angle) && (angle == 0 || angle == 90 || angle == 180);
    if (!angle_ok) {
        flag("angle_deg must be 0, 90, or 180");
    }
    if (!parse_int(fields[3], rotation)
        || (rotation != 0 && rotation != 90 && rotation != -90 && rotation != 180)
        || (angle_ok && rotation != angle && rotation != -angle)) {
        flag("rotation_deg must match angle_deg and the allowed signed turns");
    }
    if (!parse_int(fields[4], reference) || reference < 0 || reference > 270 || reference % 90 != 0) {
        flag("reference_deg must be 0, 90, 180, or 270");
    }
    if (!parse_int(fields[5], shape) || shape < 1 || shape > 3) {
        flag("shape_id must be 1, 2, or 3");
    }
}

template <class Flag>
void validate_browser(const Fields& fields, std::size_t count, std::unordered_set<std::string>& ids, std::string& mapping, Flag flag)
{
    const bool spatial = count >= 13;
    std::string_view same_key = "F";
    if (count == 14) {
        const auto current = fields[13];
        if (current != "same_f" && current != "same_j") {
            flag("key_mapping must be same_f or same_j");
        } else if (!mapping.empty() && mapping != current) {
            flag("key_mapping must stay constant within a session");
        } else {
            mapping = current;
        }
        if (current == "same_j") same_key = "J";
    }
    int trial = 0;
    if (!parse_int(fields[0], trial) || trial < 1) {
        flag("trial must be a positive integer");
    } else if (!ids.emplace(std::to_string(trial)).second) {
        flag("duplicate trial");
    }

    const auto first = spatial ? "same" : "circle";
    const auto second = spatial ? "mirror" : "square";
    const auto condition = fields[1];
    if (condition != first && condition != second) {
        flag(spatial ? "condition must be same or mirror" : "condition must be circle or square");
    }
    if (spatial) {
        validate_rotation(fields, flag);
    }

    const std::size_t offset = spatial ? 6 : 2;
    int fixation = 0;
    if (!parse_int(fields[offset], fixation) || fixation < 550 || fixation > 950) {
        flag("fixation_ms must be an integer between 550 and 950");
    }

    const auto expected = fields[offset + 1];
    const auto response = fields[offset + 2];
    const auto latency = fields[offset + 3];
    const auto outcome = fields[offset + 4];
    const auto correct = fields[offset + 5];
    const auto eligible = fields[offset + 6];
    const bool key_valid = expected == "F" || expected == "J";
    if (!key_valid || (condition == first && expected != same_key)
        || (condition == second && expected == same_key)) {
        flag("expected_key must match the condition");
    }

    if (outcome == "timeout" || outcome == "interrupted") {
        if (!response.empty() || !latency.empty()) {
            flag("timeout and interrupted trials require blank response_key and reaction_ms");
        }
        if (correct != (outcome == "timeout" ? "0" : "") || eligible != "0") {
            flag("correct and valid_for_rt do not match the no-response outcome");
        }
        return;
    }
    if (outcome != "correct" && outcome != "incorrect") {
        flag("outcome must be correct, incorrect, timeout, or interrupted");
        return;
    }

    const bool response_valid = response == "F" || response == "J";
    if (!response_valid) {
        flag("recorded response_key must be F or J");
    }
    if (key_valid && response_valid && (response == expected) != (outcome == "correct")) {
        flag("outcome does not match expected_key and response_key");
    }
    if (correct != (outcome == "correct" ? "1" : "0")) {
        flag("correct does not match outcome");
    }

    int tenths = 0;
    const bool latency_valid = parse_latency(latency, tenths) && tenths <= (spatial ? 35000 : 16000);
    if (!latency_valid) {
        flag("reaction_ms must be a nonnegative time within the task response window");
    }
    // Exactly 100.0 may have been rounded up from just below 100 before export.
    if ((eligible != "0" && eligible != "1")
        || (eligible == "1" && (outcome != "correct" || (latency_valid && tenths < 1000)))
        || (eligible == "0" && outcome == "correct" && latency_valid && tenths > 1000)) {
        flag("valid_for_rt does not match the outcome and reaction time");
    }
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
    const auto count = line == header ? 4u : line == shape_header ? 9u : line == rotation_header ? 13u : line == balanced_header ? 14u : 0u;
    if (count == 0) {
        errors << "Invalid CSV header. Expected a supported trial format.\n";
        return input_error;
    }

    std::unordered_set<std::string> ids;
    std::string mapping;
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

        Fields fields{};
        if (!split_fields(line, fields, count)) {
            flag("expected exactly " + std::to_string(count) + " comma-separated fields");
        } else {
            if (count == 4) {
                validate_legacy(fields, ids, flag);
            } else {
                validate_browser(fields, count, ids, mapping, flag);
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
