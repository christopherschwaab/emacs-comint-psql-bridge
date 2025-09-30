#ifndef ANSI_ESCAPE_EVALUATOR_H_
#define ANSI_ESCAPE_EVALUATOR_H_

#include <stdlib.h>
#include <stdbool.h>

typedef enum  ansi_escape_code {
  ANSI_CONTROL_SEQUENCE_UNKNOWN = '\0',
  ANSI_CONTROL_SEQUENCE_OS_COMMAND = '\1',
  ANSI_CONTROL_SEQUENCE_CONTROL = '\2',
  ANSI_CONTROL_SEQUENCE_PRIVATE = '\3',
  ANSI_CONTROL_SEQUENCE_MOVE_CURSOR = 'H',
  ANSI_CONTROL_SEQUENCE_ERASE = 'J',
  ANSI_CONTROL_SEQUENCE_TEXT_FORMAT = 'm',
} ansi_escape_code_t;

typedef enum ansi_escape_evaluator_state {
  ANSI_ESCAPE_EVALUATOR_STATE_READY,
  ANSI_ESCAPE_EVALUATOR_ESC_RECEIVED,
  ANSI_ESCAPE_EVALUATOR_START_PARSING_ARGS,
  ANSI_ESCAPE_EVALUATOR_PARSING_ARGS,
  ANSI_ESCAPE_EVALUATOR_STATE_OSC,
  ANSI_ESCAPE_EVALUATOR_OSC_ARG,
} ansi_escape_evaluator_state_t;

typedef struct ansi_input_buffer {
    size_t position;
    size_t length;
    const char *input;
} ansi_input_buffer_t;

enum {
  ANSI_ESCAPE_EVALUATOR_ENV_STACK_SIZE = 32
};

typedef struct ansi_escape_evaluator_env {
  size_t stack_position;
  // NOTE(chris): no idea how big this should be
  int stack[ANSI_ESCAPE_EVALUATOR_ENV_STACK_SIZE];
  bool private_mode;
  union {
    int number;
  } value;
} ansi_escape_evaluator_env_t;

typedef struct ansi_escape_evaluator_ctx {
    ansi_input_buffer_t buf;
    ansi_escape_evaluator_state_t state;
    ansi_escape_evaluator_env_t env;
} ansi_escape_evaluator_ctx_t;

typedef enum parse_result {
  PARSE_RESULT_FAILED,
  PARSE_RESULT_NEED_MORE,
  PARSE_RESULT_SUCCESS,
} parse_result_t;

parse_result_t peek(ansi_input_buffer_t *buf, char *c);
parse_result_t next(ansi_input_buffer_t *buf, char *c);
parse_result_t eat(ansi_input_buffer_t *buf);
parse_result_t step_evaluator(ansi_escape_evaluator_env_t *env, ansi_escape_evaluator_state_t *state, char c, ansi_escape_code_t *escape_code);
parse_result_t evaluate_ansi_escape(ansi_escape_evaluator_ctx_t *parser, ansi_escape_code_t *escape_code);
ansi_input_buffer_t make_ansi_input_buffer(const char *input, size_t length);
ansi_escape_evaluator_ctx_t make_ansi_escape_evaluator_ctx(const char *input, size_t length);

enum {
  ESC = 0x1b,
  CSI = '[',
  OSC = ']',
  BEL = 0x07
};

#endif // ANSI_ESCAPE_EVALUATOR_H_
