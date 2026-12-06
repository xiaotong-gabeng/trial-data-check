# Trial Data Check

[![Build and test](https://github.com/xiaotong-gabeng/trial-data-check/actions/workflows/cmake.yml/badge.svg)](https://github.com/xiaotong-gabeng/trial-data-check/actions/workflows/cmake.yml)

`trialcheck` is a C++17 command-line tool for checking simulated reaction-time experiment records before analysis. It reports malformed rows, missing fields, duplicate trial IDs, and values outside the project’s accepted format. Each diagnostic includes the physical file line number.

## Build and run

Requires CMake 3.16 or later and a C++17 compiler. Run these commands from the repository root.

```powershell
cmake -S . -B build
cmake --build build --config Release
cd build
ctest -C Release --output-on-failure
cd ..
```

With MinGW on Windows, configure with `cmake -S . -B build -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Release`. With a single-configuration Windows generator, run:

```powershell
.\build\trialcheck.exe .\samples\needs_review.csv
```

For Visual Studio’s multi-configuration generator, use `.\build\Release\trialcheck.exe`. On macOS and Linux with a single-configuration generator, use `./build/trialcheck samples/needs_review.csv`.

The sample reports seven issues across four rows:

```text
Line 3: duplicate record_id
Line 3: reaction_ms must be between 100 and 3000
Line 4: condition is missing
Line 4: reaction_ms must be an integer
Line 4: correct must be 0 or 1
Line 5: record_id is missing
Line 7: expected exactly 4 comma-separated fields
Rows: 6 | Valid: 2 | Invalid: 4 | Issues: 7
```

## Check a Reaction Time Lab export

The same command accepts both CSV exports from [Reaction Time Lab](https://github.com/xiaotong-gabeng/reaction-time-lab). Use the exact exported header. The checker recognizes the original four-column format, the nine-column shape task, and spatial rotation exports with thirteen or fourteen columns. The fourteen-column format requires a consistent key mapping and checks each expected key against that mapping.

```powershell
.\build\trialcheck.exe .\samples\reaction-time-trials.csv
.\build\trialcheck.exe .\samples\spatial-rotation-trials.csv
```

Both files contain 24 synthetic trials from the lab's example datasets. A timeout, an interruption, a wrong key, or an early response can be a valid record. The tool checks whether the exported fields agree. In particular:

- Trial numbers must be positive and unique within the file. The condition must agree with the expected F or J key, and fixation must be between 550 and 950 ms.
- Completed responses require a key and a time within the task's response window. The expected and observed keys establish whether the outcome is correct. Timeouts and interruptions require blank response fields and the corresponding correctness and eligibility values.
- The browser sets its 100 ms eligibility flag before rounding the exported reaction time. A displayed value of exactly 100 ms therefore accepts either eligibility flag for a correct response.
- Spatial rows also validate the allowed angles, signed turns, reference orientations, and pattern identifiers.

To check that a recorded browser session also follows the task design, add `--complete-session`:

```powershell
.\build\trialcheck.exe --complete-session .\samples\spatial-rotation-trials.csv
```

The session check requires trial IDs 1 through 24. Shape sessions must have 12 trials per shape. For spatial rotation, each combination of relation and angle must contain one trial at each reference orientation (0°, 90°, 180°, and 270°). Each relation must have two +90° and two −90° turns. The check counts all recorded trials, including timeouts and interruptions. Session diagnostics follow the row summary, and a session-level failure returns exit code 1 even if every row is valid.

Use the default command to check partial exports or custom trial schedules. After validation, use the lab's Python analysis to determine how many responses qualify and summarize performance.

## Original four-column format

The first line must be `record_id,condition,reaction_ms,correct`, followed by at least one row. Fields use plain commas in a fixed four-column format. Quoted values, multiline fields, and surrounding whitespace are outside this schema. LF, CRLF, a leading UTF-8 BOM, and a final row without a newline are accepted. Blank data lines are reported as malformed rows.

| Column | Accepted values |
| --- | --- |
| `record_id` | Unique, case-sensitive text made of ASCII letters, digits, hyphens, or underscores |
| `condition` | `control` or `treatment` |
| `reaction_ms` | Integer from 100 to 3000 inclusive |
| `correct` | `0` or `1` |

The time range is an example rule for this project’s synthetic data. An actual study should use its protocol’s thresholds. Structurally valid rows can produce several field diagnostics. A syntactically valid ID is reserved when first encountered in a four-field row, even if another field in that row fails. Rows with the wrong number of fields receive one structural diagnostic.

| Exit code | Meaning |
| --- | --- |
| `0` | All rows passed, or help was requested |
| `1` | A data row failed validation or a requested session-design check failed |
| `2` | Invalid usage, unreadable file, invalid header, or no data rows |

Data diagnostics and the summary go to standard output. Input errors go to standard error.

## Implementation and tests

GitHub Actions builds the tool in Release mode and runs the existing CTest suite on Windows with MSVC and Linux with the runner's default C++ compiler. The workflow runs on pushes to `main`, pull requests, and manual requests. The status badge links to the logs for each platform. Tests cover output text and exit codes, malformed rows, supported export formats, reversed key mappings, and whole-session balance.

The program reads one line at a time, uses `std::from_chars` for integer parsing, and tracks previously seen IDs in an `std::unordered_set`. Memory used for duplicate checks grows with the number of unique IDs. The CTest suite checks the exact output and exit code for clean and mixed samples, line endings, numeric edge cases, malformed input, and command-line usage.
