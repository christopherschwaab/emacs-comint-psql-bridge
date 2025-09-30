#ifndef LOG_H_
#define LOG_H_

#include <windows.h>

#define MAX_PATH_LENGTH 32767

int asprintf(char **s, const char *fmt, ...);
void open_log();
void log_wmsg(const wchar_t *msg);
void log_msg(const char *msg);
void log_msgf(const char *fmt, ...);
void log_bytes(const char *msg, size_t length);

#endif // LOG_H_
