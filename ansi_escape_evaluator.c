#include "ansi_escape_evaluator.h"
#include "log.h"

#include <stdbool.h>
#include <ctype.h>
#include <stdio.h>

parse_result_t peek(ansi_input_buffer_t *buf, char *c) {
    if (buf->position >= buf->length) {
      return PARSE_RESULT_NEED_MORE;
    }

    *c = buf->input[buf->position];
    return PARSE_RESULT_SUCCESS;
}

parse_result_t next(ansi_input_buffer_t *buf, char *c) {
    if (buf->position >= buf->length) {
      return PARSE_RESULT_NEED_MORE;
    }

    *c = buf->input[buf->position];
    buf->position++;
    return PARSE_RESULT_SUCCESS;
}

parse_result_t eat(ansi_input_buffer_t *buf) {
    buf->position++;
    return PARSE_RESULT_SUCCESS;
}

parse_result_t step_evaluator(ansi_escape_evaluator_env_t *env, ansi_escape_evaluator_state_t *state, char c, ansi_escape_code_t *escape_code) {
  switch (*state) {
  case ANSI_ESCAPE_EVALUATOR_STATE_READY:
    if (c == ESC) {
      *state = ANSI_ESCAPE_EVALUATOR_ESC_RECEIVED;
      return PARSE_RESULT_SUCCESS;
    }
    break;

  case ANSI_ESCAPE_EVALUATOR_ESC_RECEIVED:
    if (c == CSI) {
      *state = ANSI_ESCAPE_EVALUATOR_START_PARSING_ARGS;
      return PARSE_RESULT_SUCCESS;
    } else if (c == OSC) {
      *state = ANSI_ESCAPE_EVALUATOR_STATE_OSC;
      return PARSE_RESULT_SUCCESS;
    }
    break;

  case ANSI_ESCAPE_EVALUATOR_START_PARSING_ARGS:
    *state = ANSI_ESCAPE_EVALUATOR_PARSING_ARGS;
    if (c == '?') {
      env->private_mode = true;
      return PARSE_RESULT_SUCCESS;
    }
    // fallthrough
  case ANSI_ESCAPE_EVALUATOR_PARSING_ARGS:
    if (isdigit(c)) {
      env->value.number = env->value.number * 10 + c - '0';
      return PARSE_RESULT_SUCCESS;
    }

    if (c == ';') {
      // NOTE(chris): if no arg value is present, interpret it as a default value of 0
      env->stack[env->stack_position] = env->value.number;
      env->value.number = 0;
      env->stack_position++;
      return PARSE_RESULT_SUCCESS;
    }

    switch (c) {
    case ANSI_CONTROL_SEQUENCE_MOVE_CURSOR:
    case ANSI_CONTROL_SEQUENCE_ERASE:
    case ANSI_CONTROL_SEQUENCE_TEXT_FORMAT:
      *escape_code = (ansi_escape_code_t) c;
      break;


    default:
      *escape_code = env->private_mode
        ? ANSI_CONTROL_SEQUENCE_PRIVATE
        : ANSI_CONTROL_SEQUENCE_CONTROL;
      break;
    }

    *state = ANSI_ESCAPE_EVALUATOR_STATE_READY;
    return PARSE_RESULT_SUCCESS;
    break;

  case ANSI_ESCAPE_EVALUATOR_STATE_OSC:
    if (isdigit(c)) {
      return PARSE_RESULT_SUCCESS;
    } else if (c == ';') {
      *state = ANSI_ESCAPE_EVALUATOR_OSC_ARG;
      return PARSE_RESULT_SUCCESS;
    }
    break;

  case ANSI_ESCAPE_EVALUATOR_OSC_ARG:
    if (c == BEL) {
      *escape_code = ANSI_CONTROL_SEQUENCE_OS_COMMAND;
      *state = ANSI_ESCAPE_EVALUATOR_STATE_READY;
    }

    return PARSE_RESULT_SUCCESS;
    break;

  default:
    break;
  }

  return PARSE_RESULT_FAILED;
}

parse_result_t evaluate_ansi_escape(ansi_escape_evaluator_ctx_t *parser, ansi_escape_code_t *escape_code) {
  parse_result_t result = PARSE_RESULT_FAILED;
  char c = '\0';
  while ((result = peek(&parser->buf, &c)) == PARSE_RESULT_SUCCESS) {
    if (step_evaluator(&parser->env, &parser->state, c, escape_code) == PARSE_RESULT_SUCCESS) {
      eat(&parser->buf);
    }

    if (parser->state == ANSI_ESCAPE_EVALUATOR_STATE_READY) {
      break;
    }
  }

  return result;
}

ansi_input_buffer_t make_ansi_input_buffer(const char *input, size_t length) {
    return (ansi_input_buffer_t) {
      .position = 0,
      .length = length,
      .input = input,
    };
}

ansi_escape_evaluator_env_t make_ansi_escape_evaluator_env() {
  ansi_escape_evaluator_env_t env = {
   .stack_position = 0,
   .private_mode = false,
   .value.number = 0,
  };
  memset(env.stack, 0, ANSI_ESCAPE_EVALUATOR_ENV_STACK_SIZE);
  return env;
}

ansi_escape_evaluator_ctx_t make_ansi_escape_evaluator_ctx(const char *input, size_t length) {
  return (ansi_escape_evaluator_ctx_t) {
    .buf = make_ansi_input_buffer(input, length),
    .state = ANSI_ESCAPE_EVALUATOR_STATE_READY,
    .env = make_ansi_escape_evaluator_env(),
  };
}
