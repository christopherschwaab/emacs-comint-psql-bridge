#include "ansi_escape_evaluator.h"
#include "log.h"

#include <assert.h>
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <wchar.h>

#define MAX_BOUND_DIGITS 4
#define FORWARD_BUF_SIZE 4096
#define WPSQL_EXE L"psql.exe"
#define MAX_COMMAND_LINE_LENGTH 32767

// NOTE these are all largely arbitrary
const short MIN_WIDTH = 8;
const short MIN_HEIGHT = 8;
const short DEFAULT_WIDTH = 512;
const short DEFAULT_HEIGHT = 256;
const short MAX_WIDTH = 4096;
const short MAX_HEIGHT = 4096;

typedef struct forward_pipe {
  HANDLE in;
  HANDLE out;
} forward_pipe_t;

void print_error(const char *msg, DWORD error) {
    LPSTR buf = NULL;
    FormatMessageA(
        FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
        NULL,
        error,
        MAKELANGID(LANG_NEUTRAL, SUBLANG_DEFAULT),
        (LPSTR) &buf,
        0,
        NULL);

    fprintf(stderr, "%s failed with error %lu: %s\n", msg, error, buf);
    LocalFree(buf);
}

void print_last_error(const char *msg) {
    print_error(msg, GetLastError());
}

void pdie(const char *msg) {
  print_last_error(msg);
  exit(1);
}

LPWSTR get_command_line_args(LPWSTR cli) {
    if (NULL == cli) {
        return NULL;
    }

    LPWSTR p = cli;
    if (L'\"' == *p) {
        ++p;
        while (*p) {
            if (*p == L'\"') {
                // Count backslashes immediately preceding this quote
                LPWSTR q = p;
                size_t backslashes = 0;
                --q;
                while (q >= cli && *q == L'\\') {
                    ++backslashes;
                    --q;
                }

                // If an even number of backslashes, this quote terminates the quote
                if ((backslashes % 2) == 0) {
                    // skip the terminating quote
                    ++p;
                    break;
                }
            }
            ++p;
        }
    } else {
        while (*p && *p != L' ' && *p != L'\t') {
            ++p;
        }
    }

    return p;
}

DWORD WINAPI forward_input(LPVOID param) {
    forward_pipe_t pipes = *(forward_pipe_t *) param;

    char buf[FORWARD_BUF_SIZE];
    DWORD bytes_read = 0;

    while (ReadFile(pipes.in, buf, FORWARD_BUF_SIZE, &bytes_read, NULL) && bytes_read > 0) {
        // Conpty seemingly _requires_ \r\n in line mode which is used by psql
        CHAR crln_buf[FORWARD_BUF_SIZE * 2];
        DWORD crlf_size = 0;
        for (DWORD i = 0; i < bytes_read; i++) {
            if (buf[i] == '\n' && (i == 0 || buf[i-1] != '\r')) {
                crln_buf[crlf_size++] = '\r';
            }
            crln_buf[crlf_size++] = buf[i];
        }

        if (!WriteFile(pipes.out, crln_buf, crlf_size, NULL, NULL)) {
            fprintf(stderr, "failed to forward input from emacs to psql: %ld", GetLastError());
        }
    }

    return 0;
}

void forward_output(forward_pipe_t pipes) {
    char in_buf[FORWARD_BUF_SIZE];
    char out_buf[FORWARD_BUF_SIZE];
    DWORD bytes_read = 0;

    parse_result_t parse_result = PARSE_RESULT_SUCCESS;
    while (ReadFile(pipes.in, in_buf, FORWARD_BUF_SIZE, &bytes_read, NULL) && bytes_read > 0) {
        char *out = out_buf;
        DWORD written = 0;
        log_bytes(in_buf, bytes_read);

        for (DWORD position = 0; position < bytes_read; ++position) {
            if (in_buf[position] == ESC || parse_result == PARSE_RESULT_NEED_MORE) {
                ansi_escape_code_t escape_code = ANSI_CONTROL_SEQUENCE_UNKNOWN;
                ansi_escape_evaluator_ctx_t evaluator_ctx = make_ansi_escape_evaluator_ctx(&in_buf[position], bytes_read - position);
                parse_result = evaluate_ansi_escape(&evaluator_ctx, &escape_code);

                if (parse_result == PARSE_RESULT_SUCCESS) {
                  switch (escape_code) {
                  case ANSI_CONTROL_SEQUENCE_MOVE_CURSOR:
                    *out = '\n';
                    out++;
                    position += evaluator_ctx.buf.position - 1;
                    break;

                  case ANSI_CONTROL_SEQUENCE_ERASE:
                  case ANSI_CONTROL_SEQUENCE_TEXT_FORMAT:
                  case ANSI_CONTROL_SEQUENCE_PRIVATE:
                  case ANSI_CONTROL_SEQUENCE_OS_COMMAND:
                    position += evaluator_ctx.buf.position - 1;
                    break;

                  case ANSI_CONTROL_SEQUENCE_UNKNOWN:
                  case ANSI_CONTROL_SEQUENCE_CONTROL:
                  default:
                    // FIXME if we parsed this over our buffer boundary we'll
                    // have lost the escape code. Probably need to save it
                    // somewhere special to emit back to emacs if it's not something
                    // we want to give specific handling to.
                    *out = in_buf[position];
                    break;
                  }
                }
            } else {
                *out = in_buf[position];
                out++;
            }
        }

        assert(out >= out_buf && out <= out_buf + FORWARD_BUF_SIZE);
        if (!WriteFile(pipes.out, out_buf, out - out_buf, &written, NULL)) {
            fprintf(stderr, "failed to forward output from psql to emacs: %ld", GetLastError());
        }
    }
}

short clamp(short x, short min, short max) {
  return (short) (x < min ? min : x > max ? max : x);
}

COORD get_bounds() {
    char width_str[MAX_BOUND_DIGITS+1];
    char height_str[MAX_BOUND_DIGITS+1];
    width_str[0] = '\0';
    height_str[0] = '\0';

    GetEnvironmentVariableA("EMACS_COMINT_PSQL_BRIDGE_WIDTH", width_str, sizeof(width_str));
    GetEnvironmentVariableA("EMACS_COMINT_PSQL_BRIDGE_HEIGHT", height_str, sizeof(height_str));

    short width = (short) atoi(width_str);
    short height = (short) atoi(height_str);

    return (COORD) {
        .X = (short) (width == 0 ? DEFAULT_WIDTH : clamp(width, MIN_WIDTH, MAX_WIDTH)),
        .Y = (short) (height == 0 ? DEFAULT_HEIGHT : clamp(height, MIN_HEIGHT, MAX_HEIGHT))
    };
}

wchar_t *get_psql_exe(DWORD *length) {
    wchar_t *psql = malloc(sizeof(wchar_t) * MAX_PATH_LENGTH);
    DWORD psql_length = GetEnvironmentVariableW(L"EMACS_COMINT_PSQL_BRIDGE_PSQL", psql, MAX_PATH_LENGTH);
    if (0 == psql_length) {
        *length = sizeof(WPSQL_EXE);
        return WPSQL_EXE;
    }

    *length = psql_length;
    return psql;
}

int wmain(int argc, wchar_t *argv[]) {
    open_log();

    LPWSTR args = get_command_line_args(GetCommandLineW());
    LPWSTR command = malloc(sizeof(wchar_t) * MAX_COMMAND_LINE_LENGTH);
    *command = L'\0';

    DWORD psql_exe_length = 0;
    wchar_t *psql_exe = get_psql_exe(&psql_exe_length);
    wcscpy_s(command, MAX_COMMAND_LINE_LENGTH, psql_exe);
    wcscat_s(command, MAX_COMMAND_LINE_LENGTH - psql_exe_length, args);

    HANDLE h_emacs_stdin = GetStdHandle(STD_INPUT_HANDLE);
    HANDLE h_emacs_stdout = GetStdHandle(STD_OUTPUT_HANDLE);

    HANDLE h_con_in = CreateFileA(
        "CONIN$",
        GENERIC_READ | GENERIC_WRITE,
        FILE_SHARE_READ | FILE_SHARE_WRITE,
        NULL,
        OPEN_EXISTING,
        0,
        NULL);
    HANDLE h_con_out = CreateFileA(
        "CONOUT$",
        GENERIC_WRITE | GENERIC_READ,
        FILE_SHARE_READ | FILE_SHARE_WRITE,
        NULL,
        OPEN_EXISTING,
        0,
        NULL);
    SetStdHandle(STD_INPUT_HANDLE, h_con_in);
    SetStdHandle(STD_OUTPUT_HANDLE, h_con_out);

    SECURITY_ATTRIBUTES security_attributes = { sizeof(SECURITY_ATTRIBUTES), NULL, TRUE };

    HANDLE h_psql_in = NULL;
    HANDLE h_psql_out = NULL;
    HANDLE h_out_write = NULL;
    HANDLE h_in_read = NULL;

    if (!CreatePipe(&h_in_read, &h_psql_in, &security_attributes, 0)) {
        DWORD err = GetLastError();
        fprintf(stderr, "ERROR: failed to create pty input pipe\r\n");
        print_error("CreatePipe", err);
        exit(1);
    }
    if (!CreatePipe(&h_psql_out, &h_out_write, &security_attributes, 0)) {
        DWORD err = GetLastError();
        fprintf(stderr, "ERROR: failed to create pty output pipe\r\n");
        print_error("CreatePipe", err);
        exit(1);
    }

    SetHandleInformation(h_psql_in, HANDLE_FLAG_INHERIT, 0);
    SetHandleInformation(h_psql_out, HANDLE_FLAG_INHERIT, 0);

    HPCON h_pc = NULL;
    COORD bounds = get_bounds();
    if (FAILED(CreatePseudoConsole(bounds, h_in_read, h_out_write, 0, &h_pc))) {
        pdie("CreatePseudoConsole");
    }

    CloseHandle(h_in_read);
    CloseHandle(h_out_write);

    STARTUPINFOEXW startup_info = {0};
    startup_info.StartupInfo.cb = sizeof(STARTUPINFOEXW);
    startup_info.StartupInfo.dwFlags |= STARTF_USESTDHANDLES;
    SIZE_T attr_size = 0;
    InitializeProcThreadAttributeList(NULL, 1, 0, &attr_size);
    startup_info.lpAttributeList = (LPPROC_THREAD_ATTRIBUTE_LIST)malloc(attr_size);
    if (!InitializeProcThreadAttributeList(startup_info.lpAttributeList, 1, 0, &attr_size)) {
        pdie("InitializeProcThreadAttributeList");
    }

    BOOL attr_setup_ok = UpdateProcThreadAttribute(
        startup_info.lpAttributeList,
        0,
        PROC_THREAD_ATTRIBUTE_PSEUDOCONSOLE,
        h_pc,
        sizeof(HPCON),
        NULL,
        NULL);
    if (!attr_setup_ok) {
        pdie("UpdateProcThreadAttribute");
    }

    // TODO I guess we probably don't need this, it just makes psql use
    //      stdin/stdout instead of CONIN$/CONOUT$ explicitly
    SetEnvironmentVariableA("OSTYPE", "msys");
    PROCESS_INFORMATION proc_info;
    if (!CreateProcessW(
        NULL,
        command,
        NULL,
        NULL,
        FALSE,
        EXTENDED_STARTUPINFO_PRESENT | CREATE_UNICODE_ENVIRONMENT,
        NULL,
        NULL,
        &startup_info.StartupInfo,
        &proc_info)) {
        pdie("CreateProcessW");
    }

    CloseHandle(proc_info.hThread);
    CloseHandle(h_pc);
    free(startup_info.lpAttributeList);
    free(command);

    forward_pipe_t input_pipes = {
      .in = h_emacs_stdin,
      .out = h_psql_in
    };
    HANDLE h_input_thread = CreateThread(NULL, 0, forward_input, &input_pipes, 0, NULL);

    forward_pipe_t output_pipes = {
      .in = h_psql_out,
      .out = h_emacs_stdout
    };
    forward_output(output_pipes);

    return 0;
}
