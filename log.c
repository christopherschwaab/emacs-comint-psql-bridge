#include "log.h"

#include <stdio.h>
#include <windows.h>

HANDLE h_log = NULL;

int vasprintf(char **s, const char *fmt, va_list args) {
    int length = vsnprintf(NULL, 0, fmt, args);
    if (length == -1) {
        return -1;
    }
    size_t buf_size = (size_t) length + 1;
    char *buf = (char*) malloc(buf_size);
    if (buf == NULL) {
        return -1;
    }
    int result = vsnprintf(buf, buf_size, fmt, args);
    if (result == -1) {
        free(buf);
        return -1;
    }

    *s = buf;
    return result;
}

int asprintf(char **s, const char *fmt, ...) {
    va_list args = NULL;
    va_start(args, fmt);
    int result = vasprintf(s, fmt, args);
    va_end(args);
    return result;
}

void open_log() {
    wchar_t *path = malloc(sizeof(wchar_t) * MAX_PATH_LENGTH);
    DWORD path_length = GetEnvironmentVariableW(L"EMACS_COMINT_PSQL_BRIDGE_LOG", path, MAX_PATH_LENGTH);
    if (path_length > 0) {
        h_log = CreateFileW(path, GENERIC_WRITE, FILE_SHARE_READ, NULL, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    }
}

void log_wmsg(const wchar_t *msg) {
    if (h_log != NULL && msg != NULL) {
        DWORD written = 0;
        WriteFile(h_log, msg, wcslen(msg) * sizeof(wchar_t), &written, NULL);
    }
}

void log_msg(const char *msg) {
    if (h_log != NULL && msg != NULL) {
        DWORD written = 0;
        WriteFile(h_log, msg, strlen(msg), &written, NULL);
    }
}

void log_vmsgf(const char *fmt, va_list args) {
  char *msg = NULL;
  if (vasprintf(&msg, fmt, args) == -1) {
    return;
  }
  log_msg(msg);
  free(msg);
}

void log_msgf(const char *fmt, ...) {
  va_list args = NULL;
  va_start(args, fmt);
  log_vmsgf(fmt, args);
  va_end(args);
}

void log_bytes(const char *msg, size_t length) {
    if (h_log != NULL && msg != NULL) {
        DWORD written = 0;
        WriteFile(h_log, msg, length, &written, NULL);
    }
}
