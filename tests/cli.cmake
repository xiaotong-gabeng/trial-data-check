file(MAKE_DIRECTORY "${TEST_DIR}")

function(check_run label expected_code expected_output expected_error)
    execute_process(
        COMMAND "${TOOL}" ${ARGN}
        RESULT_VARIABLE code
        OUTPUT_VARIABLE output
        ERROR_VARIABLE error
        TIMEOUT 10
    )
    string(REPLACE "\r\n" "\n" output "${output}")
    string(REPLACE "\r\n" "\n" error "${error}")
    if(NOT "${code}" STREQUAL "${expected_code}"
       OR NOT "${output}" STREQUAL "${expected_output}"
       OR NOT "${error}" STREQUAL "${expected_error}")
        message(FATAL_ERROR "${label} failed: code=${code}\nstdout=[${output}]\nstderr=[${error}]")
    endif()
endfunction()

set(csv_header "record_id,condition,reaction_ms,correct")
check_run("valid sample and inclusive limits" 0
    "Rows: 3 | Valid: 3 | Invalid: 0 | Issues: 0\n" "" "${SAMPLE_DIR}/clean.csv")
file(READ "${SAMPLE_DIR}/needs_review.expected.txt" expected)
string(REPLACE "\r\n" "\n" expected "${expected}")
check_run("mixed sample and exact diagnostics" 1 "${expected}" "" "${SAMPLE_DIR}/needs_review.csv")

string(ASCII 239 187 191 bom)
# CMake writes LF as CRLF in text mode on Windows.
if(CMAKE_HOST_WIN32)
    set(crlf "\n")
else()
    set(crlf "\r\n")
endif()
file(WRITE "${TEST_DIR}/portable.csv" "${bom}${csv_header}${crlf}row_1,control,220,0")
check_run("UTF-8 BOM, CRLF and no final newline" 0
    "Rows: 1 | Valid: 1 | Invalid: 0 | Issues: 0\n" "" "${TEST_DIR}/portable.csv")

file(WRITE "${TEST_DIR}/edge.csv"
    "${csv_header}\nR1,other,123x,\nR1,treatment,99999999999999999999,1\n\nR4,control,200,0,extra\ninvalid id,control, 500,1\n")
set(edge_report "Line 2: condition must be control or treatment\nLine 2: reaction_ms must be an integer\nLine 2: correct is missing\nLine 3: duplicate record_id\nLine 3: reaction_ms must be an integer\nLine 4: expected exactly 4 comma-separated fields\nLine 5: expected exactly 4 comma-separated fields\nLine 6: record_id must contain only letters, digits, '-' or '_'\nLine 6: reaction_ms must be an integer\nRows: 5 | Valid: 0 | Invalid: 5 | Issues: 9\n")
check_run("strict numbers, overflow, duplicates and malformed rows" 1
    "${edge_report}" "" "${TEST_DIR}/edge.csv")

file(WRITE "${TEST_DIR}/empty.csv" "")
check_run("empty file" 2 "" "Cannot read CSV header.\n" "${TEST_DIR}/empty.csv")
file(WRITE "${TEST_DIR}/header_only.csv" "${csv_header}\n")
check_run("header only" 2 "" "CSV input contains no data rows.\n" "${TEST_DIR}/header_only.csv")
file(WRITE "${TEST_DIR}/bad_header.csv" "wrong,header\n")
check_run("invalid header" 2 "" "Invalid CSV header. Expected: ${csv_header}\n"
    "${TEST_DIR}/bad_header.csv")

check_run("missing file" 2 "" "Cannot open input file: ${TEST_DIR}/not_found.csv\n"
    "${TEST_DIR}/not_found.csv")
check_run("missing arguments" 2 "" "Usage: trialcheck <trials.csv>\n")
check_run("help" 0 "Usage: trialcheck <trials.csv>\n" "" "--help")
