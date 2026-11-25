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
check_run("invalid header" 2 "" "Invalid CSV header. Expected a supported trial format.\n"
    "${TEST_DIR}/bad_header.csv")

check_run("missing file" 2 "" "Cannot open input file: ${TEST_DIR}/not_found.csv\n"
    "${TEST_DIR}/not_found.csv")
set(usage "Usage: trialcheck [--complete-session] <trials.csv>\n")
check_run("missing arguments" 2 "" "${usage}")
check_run("missing session filename" 2 "" "${usage}" "--complete-session")
check_run("help" 0 "${usage}" "" "--help")

set(shape_header "trial,condition,fixation_ms,expected_key,response_key,reaction_ms,outcome,correct,valid_for_rt")
set(rotation_header "trial,condition,angle_deg,rotation_deg,reference_deg,shape_id,fixation_ms,expected_key,response_key,reaction_ms,outcome,correct,valid_for_rt")
set(clean_browser "Rows: 24 | Valid: 24 | Invalid: 0 | Issues: 0\n")
check_run("shape export including an early correct trial, a timeout and an interruption" 0
    "${clean_browser}" "" "${SAMPLE_DIR}/reaction-time-trials.csv")
check_run("rotation export including both 90 degree directions" 0
    "${clean_browser}" "" "${SAMPLE_DIR}/spatial-rotation-trials.csv")

file(WRITE "${TEST_DIR}/rounding.csv" "${shape_header}\n1,circle,550,F,F,100,correct,1,0\n2,square,950,J,J,100,correct,1,1\n3,circle,550,F,F,1600,correct,1,1\n")
check_run("eligibility rounding boundary and response window" 0
    "Rows: 3 | Valid: 3 | Invalid: 0 | Issues: 0\n" "" "${TEST_DIR}/rounding.csv")

file(WRITE "${TEST_DIR}/response-errors.csv"
    "${shape_header}\n1,circle,620,F,F,99.9,correct,1,1\n01,square,620,J,,122,timeout,0,0\n3,circle,620,F,J,120,correct,1,1\n4,square,620,J,J,1600.1,correct,1,1\n")
set(response_report "Line 2: valid_for_rt does not match the outcome and reaction time\nLine 3: duplicate trial\nLine 3: timeout and interrupted trials require blank response_key and reaction_ms\nLine 4: outcome does not match expected_key and response_key\nLine 5: reaction_ms must be a nonnegative time within the task response window\nRows: 4 | Valid: 0 | Invalid: 4 | Issues: 5\n")
check_run("shape rows with contradictory data" 1 "${response_report}" "" "${TEST_DIR}/response-errors.csv")

file(WRITE "${TEST_DIR}/rotation-errors.csv"
    "${rotation_header}\n1,mirror,90,180,45,4,620,F,,,interrupted,0,1\n2,same,0,0,0\n")
set(rotation_report "Line 2: rotation_deg must match angle_deg and the allowed signed turns\nLine 2: reference_deg must be 0, 90, 180, or 270\nLine 2: shape_id must be 1, 2, or 3\nLine 2: expected_key must match the condition\nLine 2: correct and valid_for_rt do not match the no-response outcome\nLine 3: expected exactly 13 comma-separated fields\nRows: 2 | Valid: 0 | Invalid: 2 | Issues: 6\n")
check_run("rotation rows with angle or interruption errors" 1 "${rotation_report}" "" "${TEST_DIR}/rotation-errors.csv")

set(balanced_header "${rotation_header},key_mapping")
file(WRITE "${TEST_DIR}/balanced.csv" "${balanced_header}\n1,same,90,-90,270,1,841,J,J,517,correct,1,1,same_j\n2,mirror,0,0,0,1,841,F,F,517,correct,1,1,same_j\n")
check_run("reversed mapping" 0 "Rows: 2 | Valid: 2 | Invalid: 0 | Issues: 0\n" "" "${TEST_DIR}/balanced.csv")
file(APPEND "${TEST_DIR}/balanced.csv" "3,same,90,90,90,1,841,F,F,517,correct,1,1,same_f\n")
check_run("mixed mapping" 1 "Line 4: key_mapping must stay constant within a session\nRows: 3 | Valid: 2 | Invalid: 1 | Issues: 1\n" "" "${TEST_DIR}/balanced.csv")

set(complete_report "${clean_browser}Session: complete and balanced.\n")
check_run("complete shape session" 0 "${complete_report}" ""
    "--complete-session" "${SAMPLE_DIR}/reaction-time-trials.csv")
check_run("complete historical rotation session" 0 "${complete_report}" ""
    "--complete-session" "${SAMPLE_DIR}/spatial-rotation-trials.csv")
check_run("legacy row schema has no session design" 2 ""
    "--complete-session requires a Reaction Time Lab export.\n"
    "--complete-session" "${SAMPLE_DIR}/clean.csv")
check_run("short shape session passes row validation and fails completeness" 1
    "Rows: 3 | Valid: 3 | Invalid: 0 | Issues: 0\nSession: expected trial IDs 1 through 24.\nSession: expected 12 circle and 12 square trials (found 2 circle, 1 square).\n"
    "" "--complete-session" "${TEST_DIR}/rounding.csv")

file(READ "${SAMPLE_DIR}/spatial-rotation-trials.csv" rotation_sample)
string(REPLACE "1,same,90,-90,270," "1,same,90,90,0," unbalanced_rotation "${rotation_sample}")
if("${unbalanced_rotation}" STREQUAL "${rotation_sample}")
    message(FATAL_ERROR "The rotation sample changed. Update the balance regression fixture.")
endif()
file(WRITE "${TEST_DIR}/unbalanced-rotation.csv" "${unbalanced_rotation}")
check_run("row-valid rotation with repeated orientation and biased direction" 1
    "${clean_browser}Session: expected one trial per reference orientation for same at 90 degrees.\nSession: expected two +90 and two -90 turns for same.\n"
    "" "--complete-session" "${TEST_DIR}/unbalanced-rotation.csv")
