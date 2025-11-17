#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <string.h>
#include <signal.h>
#include <fcntl.h>
#include <time.h>
#include <glob.h>
#include <vector>
#include <string>
#include <cctype>
#include <iostream>
#include <sstream>
#include <errno.h>
#include <limits.h>

#include "command.h"
#include "tokenizer.h"

static FILE *logFile = nullptr;

static void sigint_handler(int /*sig*/)
{
    write(STDOUT_FILENO, "\n", 1);
    Command::_currentCommand.prompt();
}

static void write_log_child(pid_t pid, int status)
{
    if (!logFile)
    {
        logFile = fopen("log.txt", "a");
    }
    if (!logFile)
        return;

    time_t now = time(nullptr);
    char *ts = ctime(&now);
    char timestr[256] = "unknown time";
    if (ts)
    {
        strncpy(timestr, ts, sizeof(timestr)-1);
        timestr[sizeof(timestr)-1] = '\0';
        size_t nl = strcspn(timestr, "\n");
        timestr[nl] = '\0';
    }

    if (WIFEXITED(status))
    {
        fprintf(logFile, "[%s] Child process %d terminated with status %d\n", timestr, pid, WEXITSTATUS(status));
    }
    else if (WIFSIGNALED(status))
    {
        fprintf(logFile, "[%s] Child process %d terminated by signal %d\n", timestr, pid, WTERMSIG(status));
    }
    else
    {
        fprintf(logFile, "[%s] Child process %d terminated (status %d)\n", timestr, pid, status);
    }
    fflush(logFile);
}

static void sigchld_handler(int /*sig*/)
{
    int status;
    pid_t pid;
    while ((pid = waitpid(-1, &status, WNOHANG)) > 0)
    {
        write_log_child(pid, status);
    }
}

static bool hasWildcard(const std::string &s)
{
    return s.find('*') != std::string::npos || s.find('?') != std::string::npos;
}

static std::vector<std::string> expandWildcards(const std::string &pattern)
{
    std::vector<std::string> results;
    glob_t globbuf;
    int flags = GLOB_TILDE | GLOB_NOCHECK;
    if (glob(pattern.c_str(), flags, nullptr, &globbuf) == 0)
    {
        for (size_t i = 0; i < globbuf.gl_pathc; ++i)
            results.emplace_back(globbuf.gl_pathv[i]);
        globfree(&globbuf);
    }
    else
    {
        results.push_back(pattern);
    }
    return results;
}

void parse(std::vector<Token> &tokens)
{
    Command &cmd = Command::_currentCommand;
    cmd.clear();

    SimpleCommand *currentSimpleCommand = new SimpleCommand();

    size_t i = 0;
    while (i < tokens.size() && tokens[i].type != TOKEN_EOF)
    {
        Token &t = tokens[i];
        switch (t.type)
        {
        case TOKEN_COMMAND:
        case TOKEN_ARGUMENT:
        {
            if (hasWildcard(t.value))
            {
                std::vector<std::string> expanded = expandWildcards(t.value);
                for (const auto &s : expanded)
                    currentSimpleCommand->insertArgument(strdup(s.c_str()));
            }
            else
            {
                currentSimpleCommand->insertArgument(strdup(t.value.c_str()));
            }
            break;
        }
        case TOKEN_PIPE:
        {
            if (currentSimpleCommand->_numberOfArguments > 0)
            {
                cmd.insertSimpleCommand(currentSimpleCommand);
                currentSimpleCommand = new SimpleCommand();
            }
            else
            {
                fprintf(stderr, "Syntax error: unexpected '|'\n");
            }
            break;
        }
        case TOKEN_REDIRECT: // >
        {
            if (i + 1 < tokens.size() && tokens[i + 1].type == TOKEN_ARGUMENT)
            {
                if (cmd._outFile) free(cmd._outFile);
                cmd._outFile = strdup(tokens[i + 1].value.c_str());
                cmd._append = 0;
                ++i;
            }
            else
                fprintf(stderr, "Syntax error: missing filename after '>'\n");
            break;
        }
        case TOKEN_APPEND: // >>
        {
            if (i + 1 < tokens.size() && tokens[i + 1].type == TOKEN_ARGUMENT)
            {
                if (cmd._outFile) free(cmd._outFile);
                cmd._outFile = strdup(tokens[i + 1].value.c_str());
                cmd._append = 1;
                ++i;
            }
            else
                fprintf(stderr, "Syntax error: missing filename after '>>'\n");
            break;
        }
        case TOKEN_INPUT: // <
        {
            if (i + 1 < tokens.size() && tokens[i + 1].type == TOKEN_ARGUMENT)
            {
                if (cmd._inputFile) free(cmd._inputFile);
                cmd._inputFile = strdup(tokens[i + 1].value.c_str());
                ++i;
            }
            else
                fprintf(stderr, "Syntax error: missing filename after '<'\n");
            break;
        }
        case TOKEN_ERROR: // 2>
        {
            if (i + 1 < tokens.size() && tokens[i + 1].type == TOKEN_ARGUMENT)
            {
                if (cmd._errFile) free(cmd._errFile);
                cmd._errFile = strdup(tokens[i + 1].value.c_str());
                ++i;
            }
            else
                fprintf(stderr, "Syntax error: missing filename after '2>'\n");
            break;
        }
        case TOKEN_REDIRECT_AND_ERROR: // >>&
        {
            if (i + 1 < tokens.size() && tokens[i + 1].type == TOKEN_ARGUMENT)
            {
                if (cmd._outFile) free(cmd._outFile);
                if (cmd._errFile) free(cmd._errFile);
                cmd._outFile = strdup(tokens[i + 1].value.c_str());
                cmd._errFile = strdup(tokens[i + 1].value.c_str());
                cmd._append = 1;
                cmd._out_error = 1;
                ++i;
            }
            else
                fprintf(stderr, "Syntax error: missing filename after '>>&'\n");
            break;
        }
        case TOKEN_BACKGROUND:
        {
            cmd._background = 1;
            break;
        }
        default:
            break;
        }
        ++i;
    }

    if (currentSimpleCommand->_numberOfArguments > 0)
    {
        cmd.insertSimpleCommand(currentSimpleCommand);
    }
    else
    {
        delete currentSimpleCommand;
    }

    if (cmd._numberOfSimpleCommands > 0)
        cmd.execute();
    else
    {
        cmd.clear();
        cmd.prompt();
    }
}

SimpleCommand::SimpleCommand()
{
    _numberOfAvailableArguments = 5;
    _numberOfArguments = 0;
    _arguments = (char **)malloc(_numberOfAvailableArguments * sizeof(char *));
}

void SimpleCommand::insertArgument(char *argument)
{
    if (_numberOfAvailableArguments == _numberOfArguments + 1)
    {
        _numberOfAvailableArguments *= 2;
        _arguments = (char **)realloc(_arguments, _numberOfAvailableArguments * sizeof(char *));
    }
    _arguments[_numberOfArguments] = argument;
    _arguments[_numberOfArguments + 1] = NULL;
    _numberOfArguments++;
}

Command::Command()
{
    _numberOfAvailableSimpleCommands = 1;
    _simpleCommands = (SimpleCommand **)malloc(_numberOfAvailableSimpleCommands * sizeof(SimpleCommand *));
    _numberOfSimpleCommands = 0;
    _outFile = 0;
    _inputFile = 0;
    _errFile = 0;
    _out_error = 0;
    _background = 0;
    _append = 0;
}

void Command::insertSimpleCommand(SimpleCommand *simpleCommand)
{
    if (_numberOfAvailableSimpleCommands == _numberOfSimpleCommands)
    {
        _numberOfAvailableSimpleCommands *= 2;
        _simpleCommands = (SimpleCommand **)realloc(_simpleCommands, _numberOfAvailableSimpleCommands * sizeof(SimpleCommand *));
    }
    _simpleCommands[_numberOfSimpleCommands] = simpleCommand;
    _numberOfSimpleCommands++;
}

void Command::clear()
{
    for (int i = 0; i < _numberOfSimpleCommands; ++i)
    {
        for (int j = 0; j < _simpleCommands[i]->_numberOfArguments; ++j)
            free(_simpleCommands[i]->_arguments[j]);
        free(_simpleCommands[i]->_arguments);
        free(_simpleCommands[i]);
    }
    if (_outFile) { free(_outFile); _outFile = 0; }
    if (_inputFile) { free(_inputFile); _inputFile = 0; }
    if (_errFile) { free(_errFile); _errFile = 0; }
    _numberOfSimpleCommands = 0;
    _out_error = 0;
    _background = 0;
    _append = 0;
}

void Command::print()
{
    printf("\n\n");
    printf("              COMMAND TABLE                \n");
    printf("\n");
    printf("  #   Simple Commands\n");
    printf("  --- ----------------------------------------------------------\n");
    for (int i = 0; i < _numberOfSimpleCommands; ++i)
    {
        printf("  %-3d ", i);
        for (int j = 0; j < _simpleCommands[i]->_numberOfArguments; ++j)
            printf("\"%s\" \t", _simpleCommands[i]->_arguments[j]);
        printf("\n");
    }
    printf("\n\n");
    printf("  Output       Input        Error        Err&Out       Background\n");
    printf("  ------------ ------------ ------------ ------------ ------------\n");
    printf("  %-12s %-12s %-12s %-12s %-12s\n",
           _outFile ? _outFile : "default",
           _inputFile ? _inputFile : "default",
           _errFile ? _errFile : "default",
           _out_error == 1 ? (_errFile ? _errFile : (_outFile ? _outFile : "default")) : "default",
           _background ? "YES" : "NO");
    printf("\n\n");
}

void Command::execute()
{
    print();

    if (_numberOfSimpleCommands == 0)
    {
        clear();
        prompt();
        return;
    }

    if (_numberOfSimpleCommands == 1)
    {
        char *cmd0 = _simpleCommands[0]->_arguments[0];
        if (cmd0)
        {
            if (strcmp(cmd0, "exit") == 0)
            {
                printf("Good bye!!\n");
                if (logFile) fclose(logFile);
                exit(0);
            }
            if (strcmp(cmd0, "cd") == 0)
            {
                const char *dir = nullptr;
                if (_simpleCommands[0]->_numberOfArguments > 1)
                    dir = _simpleCommands[0]->_arguments[1];
                else
                {
                    dir = getenv("HOME");
                    if (!dir) dir = "/";
                }
                printf("Changing to directory '%s'\n", dir);
                if (chdir(dir) != 0)
                    perror("cd");
                char cwd[PATH_MAX];
                if (getcwd(cwd, sizeof(cwd)))
                    printf("You are now in %s\n", cwd);
                clear();
                prompt();
                return;
            }
        }
    }

    int defaultin = dup(STDIN_FILENO);
    int defaultout = dup(STDOUT_FILENO);
    int defaulterr = dup(STDERR_FILENO);
    if (defaultin < 0 || defaultout < 0 || defaulterr < 0)
    {
        perror("dup");
        clear();
        prompt();
        return;
    }

    int fdin;
    if (_inputFile)
    {
        fdin = open(_inputFile, O_RDONLY);
        if (fdin < 0)
        {
            perror(_inputFile);
            dup2(defaultin, STDIN_FILENO);
            dup2(defaultout, STDOUT_FILENO);
            dup2(defaulterr, STDERR_FILENO);
            close(defaultin); close(defaultout); close(defaulterr);
            clear();
            prompt();
            return;
        }
    }
    else
    {
        fdin = dup(defaultin);
        if (fdin < 0)
        {
            perror("dup");
            dup2(defaultin, STDIN_FILENO);
            dup2(defaultout, STDOUT_FILENO);
            dup2(defaulterr, STDERR_FILENO);
            close(defaultin); close(defaultout); close(defaulterr);
            clear();
            prompt();
            return;
        }
    }

    pid_t lastPid = -1;

    for (int i = 0; i < _numberOfSimpleCommands; ++i)
    {
        if (dup2(fdin, STDIN_FILENO) < 0)
            perror("dup2");
        close(fdin);

        int fdout = -1;

        if (i == _numberOfSimpleCommands - 1)
        {
            if (_outFile)
            {
                int flags = O_WRONLY | O_CREAT;
                flags |= (_append ? O_APPEND : O_TRUNC);
                fdout = open(_outFile, flags, 0644);
                if (fdout < 0)
                {
                    perror(_outFile);
                    dup2(defaultin, STDIN_FILENO);
                    dup2(defaultout, STDOUT_FILENO);
                    dup2(defaulterr, STDERR_FILENO);
                    close(defaultin); close(defaultout); close(defaulterr);
                    clear();
                    prompt();
                    return;
                }
            }
            else
            {
                fdout = dup(defaultout);
                if (fdout < 0)
                {
                    perror("dup");
                    dup2(defaultin, STDIN_FILENO);
                    dup2(defaultout, STDOUT_FILENO);
                    dup2(defaulterr, STDERR_FILENO);
                    close(defaultin); close(defaultout); close(defaulterr);
                    clear();
                    prompt();
                    return;
                }
            }
        }
        else
        {
            int fdpipe[2];
            if (pipe(fdpipe) < 0)
            {
                perror("pipe");
                dup2(defaultin, STDIN_FILENO);
                dup2(defaultout, STDOUT_FILENO);
                dup2(defaulterr, STDERR_FILENO);
                close(defaultin); close(defaultout); close(defaulterr);
                clear();
                prompt();
                return;
            }
            fdout = fdpipe[1];
            fdin = fdpipe[0];
        }

        if (dup2(fdout, STDOUT_FILENO) < 0)
            perror("dup2");
        close(fdout);

        if (_errFile)
        {
            int fderr;
            int flags = O_WRONLY | O_CREAT;
            flags |= (_append ? O_APPEND : O_TRUNC);
            fderr = open(_errFile, flags, 0644);
            if (fderr < 0)
                perror(_errFile);
            else
            {
                if (dup2(fderr, STDERR_FILENO) < 0)
                    perror("dup2");
                close(fderr);
            }
        }
        else if (_out_error && _outFile)
        {
            if (dup2(STDOUT_FILENO, STDERR_FILENO) < 0)
                perror("dup2");
        }

        pid_t pid = fork();
        if (pid < 0)
        {
            perror("fork");
        }
        else if (pid == 0)
        {
            signal(SIGINT, SIG_DFL);
            char **argv = _simpleCommands[i]->_arguments;
            execvp(argv[0], argv);
            fprintf(stderr, "%s: %s\n", argv[0], strerror(errno));
            exit(1);
        }
        else
        {
            lastPid = pid;
        }
    }

    dup2(defaultin, STDIN_FILENO);
    dup2(defaultout, STDOUT_FILENO);
    dup2(defaulterr, STDERR_FILENO);
    close(defaultin);
    close(defaultout);
    close(defaulterr);

    if (!_background)
    {
        if (lastPid > 0)
        {
            sigset_t mask, orig;
            sigemptyset(&mask);
            sigaddset(&mask, SIGCHLD);
            sigprocmask(SIG_BLOCK, &mask, &orig);

            int status;
            pid_t w = waitpid(lastPid, &status, 0);

            if (w > 0)
            {
                write_log_child(w, status);
            }

            sigprocmask(SIG_SETMASK, &orig, nullptr);
        }
    }
    else
    {
        printf("[running in background]\n");
    }

    clear();
    prompt();
}

void Command::prompt()
{
    printf("myshell>");
    fflush(stdout);
}

Command Command::_currentCommand;
SimpleCommand *Command::_currentSimpleCommand = nullptr;

int main()
{
    struct sigaction sa_int;
    sa_int.sa_handler = sigint_handler;
    sigemptyset(&sa_int.sa_mask);
    sa_int.sa_flags = SA_RESTART;
    sigaction(SIGINT, &sa_int, nullptr);

    struct sigaction sa_chld;
    sa_chld.sa_handler = sigchld_handler;
    sigemptyset(&sa_chld.sa_mask);
    sa_chld.sa_flags = SA_RESTART | SA_NOCLDSTOP;
    sigaction(SIGCHLD, &sa_chld, nullptr);

    logFile = fopen("log.txt", "a");

    std::string input;
    Command::_currentCommand.prompt();

    while (true)
    {
        if (!std::getline(std::cin, input))
        {
            printf("\nGood bye!!\n");
            if (logFile) fclose(logFile);
            break;
        }

        if (input.find_first_not_of(" \t\r\n") == std::string::npos)
        {
            Command::_currentCommand.prompt();
            continue;
        }

        std::vector<Token> tokens = tokenize(input);
        parse(tokens);
    }

    return 0;
}