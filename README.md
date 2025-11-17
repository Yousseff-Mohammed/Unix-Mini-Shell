# mini-shell

A simple Unix shell implementation with support for pipelines, I/O redirection, background processes, and process termination logging.

## Project Structure

```
myshell/
├── Makefile          # Build configuration
├── command.cc        # Parser, executor, signal handling, and logging
├── command.h         # Command data structures
├── tokenizer.cc      # Tokenizer implementation
├── tokenizer.h       # Token types and tokenize() declaration
├── log.txt           # Process termination log (created at runtime)
└── testcases/        # Test scripts
```

## Features

- **Command execution** with argument parsing
- **Pipelines** using `|` operator
- **I/O redirection** with `<`, `>`, `>>`, `2>`, and `>>&`
- **Background processes** using `&`
- **Built-in commands**: `exit`, `cd`
- **Wildcard expansion** via glob
- **Process logging** to `log.txt`
- **Signal handling** for `SIGINT` and `SIGCHLD`

## Building

```bash
# Build the shell
make

# Clean build artifacts
make clean

# Build and run
make run
```

### Makefile Details

The Makefile uses `g++` with C++11 standard and includes:
- Automatic object file compilation
- Incremental builds
- Clean target that removes binaries and `log.txt`

## Architecture

### tokenizer.h / tokenizer.cc

**Token Types:**
- `TOKEN_COMMAND` / `TOKEN_ARGUMENT` - Command names and arguments
- `TOKEN_PIPE` - Pipeline operator `|`
- `TOKEN_REDIRECT` / `TOKEN_APPEND` - Output redirection `>` and `>>`
- `TOKEN_INPUT` - Input redirection `<`
- `TOKEN_ERROR` - Error redirection `2>`
- `TOKEN_REDIRECT_AND_ERROR` - Combined redirection `>>&`
- `TOKEN_BACKGROUND` - Background operator `&`
- `TOKEN_EOF` - End of input

**Function:**
```cpp
std::vector<Token> tokenize(const std::string &input);
```
Splits input into tokens, recognizing operators and distinguishing commands from arguments.

### command.h

**Data Structures:**

```cpp
struct SimpleCommand {
    int _numberOfArguments;
    char **_arguments;
    void insertArgument(char *arg);
};

struct Command {
    SimpleCommand **_simpleCommands;
    char *_outFile, *_inputFile, *_errFile;
    int _background, _append, _out_error;
    
    void parse(std::vector<Token> &tokens);
    void execute();
    void print();
    void clear();
    static void prompt();
};
```

### command.cc

**Core Functions:**

- **`parse()`** - Builds command structure from tokens
  - Handles pipelines by creating multiple `SimpleCommand` objects
  - Processes redirection operators and sets appropriate flags
  - Expands wildcards using `glob()`

- **`execute()`** - Executes the parsed command
  - Implements built-ins: `exit` (prints "Good bye!!"), `cd` (changes directory)
  - Sets up file descriptors for I/O redirection
  - Creates pipes for multi-command pipelines
  - Forks child processes and calls `execvp()`
  - Handles foreground/background process management

**Signal Handling:**

- **`SIGINT`** - Ignored by shell (prints newline and prompt)
- **`SIGCHLD`** - Reaps terminated children and logs to `log.txt`

**Process Logging:**

All child process terminations are logged to `log.txt` with single-line entries:

```
[Thu Oct 24 16:38:06 2025] Child process 12345 terminated with status 0
```

**Race Condition Prevention:**
- Foreground processes: Block `SIGCHLD` during `waitpid()`, log after wait completes
- Background processes: `SIGCHLD` handler reaps and logs automatically

## Usage

```bash
./myshell
```

### Example Commands

```bash
# Simple command
myshell> ls -la

# Pipeline
myshell> cat file.txt | grep "pattern" | wc -l

# Output redirection
myshell> echo "hello" > output.txt

# Append mode
myshell> echo "world" >> output.txt

# Input redirection
myshell> sort < unsorted.txt

# Error redirection
myshell> command 2> errors.txt

# Background process
myshell> sleep 10 &

# Built-in: change directory
myshell> cd /tmp

# Built-in: exit shell
myshell> exit
Good bye!!
```

## Testing Notes

- Tests expect **one line per process** in `log.txt`
- The shell strips newlines from `ctime()` output to maintain single-line format
- `make clean` removes `log.txt` - tests should reinitialize with `: > log.txt` if needed
- Verify working directory and file permissions if tests fail

## Implementation Highlights

1. **Tokenization** - Simple whitespace-based splitting with operator recognition
2. **Pipeline Construction** - Dynamic pipe creation between consecutive commands
3. **File Descriptor Management** - Proper setup/restoration of stdin/stdout/stderr
4. **Process Management** - Correct handling of foreground/background processes
5. **Logging Strategy** - Atomic writes to avoid race conditions between parent and signal handler

## Common Pitfalls Avoided

- ✅ Single-line log entries (newline stripped from `ctime()`)
- ✅ No double-logging (SIGCHLD blocked during foreground wait)
- ✅ No missing log entries (handler reaps all children)
- ✅ Proper file descriptor cleanup (restored after each command)
- ✅ Children reset SIGINT handler (can be interrupted)

## Requirements

- C++11 compatible compiler (g++)
- POSIX-compliant system (Linux, macOS)
- Standard library with glob support