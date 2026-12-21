# CSE3100-Honors-Project
Project for Honors Conversion

## Description
A simple C code runner: executes any code given to it using provided input files, captures output, and compares it to a desired output. Intended to be used for grading purposes. Designed to be run on Linux.

## Input Specifications
All input context is provided via a text document that is parsed using a specific format described below (heavily inspired by here-doc style). 

Example input document for reference:
```text
setup
files calculator.c num1.txt num2.txt num3.txt num4.txt sub.txt result.txt input.txt
commands <<END
gcc ./calculator.c -o ./calc
END
setup_end

test
test_name Addition
points 10
files num1.txt num2.txt calc
expected_files result.txt
expected <<END
1+2=3
END
input_file input.txt
command ./calc ./num1.txt add ./num2.txt 
test_end


test
test_name Subtraction
command ./calc ./num3.txt sub ./num4.txt
files num3.txt num4.txt calc
input <<END_TAG
3
4
END_TAG
expected_output sub.txt
points 20
test_end



test
test_name Valgrind
files calc
command valgrind --error-exitcode=99 ./calc wrong_input
timeout 60
expected_exit 99
test_end

```

### Format
Each section of input is started by a keyword, and ended via keyword_end. The two sections currently supported are test and setup. Input is parsed line by line. Sections can be separated by any number of blank lines. Note that only printable ASCII characters are accepted throughout the input .txt file, except for line feed (\n) and carriage return (\r) which are allowed. Any trailing whitespace at the end of a line is ignored, except for multi-line inputs in which spaces are literal. Each value in a field can be separated by any number of spaces. There should be no whitespace or indentation at the beginning of a line. Keywords can be in any order within a section.

Any field names are keywords so they should only be at the start of a line.  For fields that require multi-line input, use `field <<end_tag`, and type the multi-line inputs line by line, ending with `end_tag`. End tags should be a unique string of letters (A-Z, a-z, also including underscores) that aren't used in your input (use the examples above for reference). There should be no space after the "<<". If there is no end tag after "<<", an error is thrown. It is assumed that each line in a multi-line input ends with a \n. Keywords within a multi-line input are not interpreted.

File names can not have the '/' character or be '.' or "..", so any `file` or `files` field must only be the name of the file as it is named in the directory this grader is run from. Commands however, should contain './' or any necessary directory references to refer to its own files required for the command it is running. The number of files is limited to 50.

In cases where a .txt file uses CRLF line endings, the \r\n is treated as just a \n for our purposes.

### Setup Section
This section is used to perform any setup required for the other tests. All files required for all tests should be listed under the `files` field, where they are then fetched from the current working directory. Any `commands` listed are run inside the `files` directory once before any tests are executed (use example below for reference). Each test will get copies of the files they ask for which could include compiled executables made from the setup section. There can only be one setup section. `/dev/null` is used as stdin when running any commands.
#### Fields
- `files` (required): contains the names of all files required for setup and test execution. these are fetched from the current working directory that this program is run from. can not contain duplicate names
- `commands` (optional): contains all commands to be run for setup. must be multi-line, even if there is only one setup command. nothing will be run if no commands are provided. commands are run separately.
- `timeout`(optional): contains the number of seconds before a program will automatically timeout. this defaults to 120 seconds. an error is given if a program times out during setup.

### Test Section
This section is where tests are specified. All required files for the test should be listed under the `files` field. Each test will have their own sandbox directory in which the provided files are copied from the `files` directory into a `sandbox` directory where the command to be tested can be executed. The stdout, and stderr of the executed command is routed and captured in stdout.txt, and stderr.txt for comparison purposes later. Stdin is supplied via stdin.txt. Each test will get their own temp directory in the same temp parent directory as the `files` directory, containing `sandbox`, and the three .txt files. Any program which creates files will create it in the `sandbox` folder. 
#### Fields
- `files` (required): contains the names of all files required for the test. fetched from the `files` directory, made from the setup section. can not contain duplicate names
- `command`(required): contains the command that will be run for the test. typically, this is running a compiled program or something like valgrind. we will then compare this to the expected outputs. note that this is run within the `sandbox` directory. 
- `test_name`(required): contains the name of the test. used for labeling purposes when producing the final json output. should only be one continuous word (can be something like "test-1", but not "test 1"). 
- `points`(optional): contains the number of points a test should be worth if this is used for grading purposes. each test defaults to 0 points if no points value is provided. should only be one integer value. cannot be negative.
- `timeout`(optional): contains the number of seconds before a program will automatically timeout. this defaults to 120 seconds. a test will automatically fail if a program times out. should only be one integer value.
- At least one of the expected output fields is required, but any combination of them can be used:
  - `expected`: contains the expected output that is sent from the program to stdout. this is entered as multi-line input following the rules described in the format header. output from the program is captured in stdout.txt, and compared to this.
  - `expected_output`: an alternative to `expected`. contains the name of a file which contains the expected output that the program should send to stdout. ideal for cases when the stdout is very long, so typing it in the `expected` field becomes infeasible.
  - `expected_files`: contains the names of any files that are expected to be created by the program. a correct output file with the same name should be provided in the setup section so that it can be compared to the file the program created. 
  - `expected_exit`: contains the expected return code from the program. the program's return code is matched against this for comparison.
- Only one of these can be chosen:
  - `input`: contains the input/stdin for the program to be tested. entered as a multi-line input.
  - `input_file`: contains an input file which will be redirected to the stdin of the program being tested. 

### Errors
For readability, this documentation does not include every edge case for input fields. During parsing of the input file, any issues will be printed with a short explanation and line number. Tests will not be executed if this occurs. One test will show up in the results.json output which will contain text for the error. Some things that may cause errors from the spec file includes but is not limited to:
- No spec file provided
- Spec file with no tests
- Keyword in a wrong section (section doesn't have that field)
- Missing section ending keyword (setup_end, test_end)
- Text outside a section

No spec file or a spec file with no tests will result in an error. A keyword in a wrong section will return an error. 

Note that any file the program you are testing writes to or creates is limited 10 MB by default. This can be altered via MAX_FILE_BYTES in run.h.

If a test fails due to an error, unless the error code matches `expected_exit`, the test automatically fails and receives 0 points. The error text will be captured in stderr.txt and inserted into the output. If the setup section fails due to an error, the error text will be printed to stderr.

### Cleanup
After program execution, the entire temp folder (/tmp/tester-....) will be deleted after capturing the results of the scores, as well as any errors. 

### Temporary Directory Structure
```text
/tmp/tester-XXXXXX
├── files/              # copy of the files listed in setup
│   ├── calculator.c          # original input files
│   ├── num1.txt
│   ├── num2.txt
│   ├── num3.txt
│   ├── num4.txt
│   ├── sub.txt
│   ├── result.txt
│   ├── input.txt
│   └── calc            # produced by setup section
│
├── test-001/           
│   ├── sandbox/        # test's working directory
│   |   ├── num1.txt    # all files listed from 'files' are placed here
│   |   ├── num2.txt
│   |   ├── calc
│   │   └── result.txt  # produced by program execution, matched with result.txt from the expected_files field
│   ├── stdin.txt       # copied from input.txt    
│   ├── stdout.txt
│   └── stderr.txt
│
└── test-002/
    ......
```

## Output Specifications
All output is provided via a JSON format, similar to gradescope's autograder specifications. A file named "results.json" will be created in the working directory of this program.

There is a singular `tests` key whose value is a list of objects, one for each test section. Each test object contains five fields:
- `score`: this integer value is either 0 if the test failed, or equal to max_score if passed
- `max_score`: this integer value is the max score a test can have which should match the value from the `points` field in a test
- `status`: this is a string which either states "passed" if the test passed, or "failed" if the test failed
- `name`: this is a string which matches the value of the `test_name` field from the test section
- `output`: this is a string which differs depending on the `status` of a test. if a test fails, then `output` contains the reason, along with both the stdout and stderr. if a test passes, `output` contains the stdout from the program, not including any files created by the program. Output is size capped to 4096 characters, meaning both stdout and stderr will each have no more than 4096 bytes of data when being returned in results.json. A note saying the data is truncated will appear if the maximum is reached. 

Note that the size cap for `output` is only for the output json file, not when performing the tests. 

Example for reference:
```json
{"tests":
    [
        {
            "score": 2,
            "max_score": 10, 
            "status": "passed",
            "name": "Addition",
            "output": "some output",
        },
        {
            "score": 0,
            "max_score": 20,
            "status": "failed",
            "name": "Subtraction", 
            "output": "some error",
        },
        {
            "score": 0,
            "max_score": 0,
            "status":"passed",
            "name": "Valgrind",
            "output": "some output"
        }    
    ]
}

```

## Execution
Source code is provided via tester.c and can be compiled using the provided Makefile. Simply call these after cloning this repo:
`make` or `make all`

You can also download the executable and attempt to run it on Linux, however compiling on your own system is likely safer. 

#### Running the program
Use the following command format for running the tester.
`./tester <spec_file>`

The input text file should contain all the necessary setup and test information. REMEMBER, all files required for tests, setup, etc. should be in the same directory you are executing `tester` in.

Exit codes:
- `0`: Successfully ran and wrote `results.json`
- `1`: Error with spec file or couldn't write results
- `2`: Incorrect arguments

