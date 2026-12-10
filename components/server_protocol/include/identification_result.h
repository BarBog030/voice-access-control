#pragma once

#include <stdbool.h>
#include <stddef.h>

enum { MATCHED_USER_CAPACITY = 129 };
typedef struct {
    bool authenticated;
    char matched_user[MATCHED_USER_CAPACITY];
} identification_result_t;

/** Strictly parse the API's authenticated/matched_user contract. False means
 * invalid response, not an authentication rejection. Output is cleared on error. */
bool identification_result_parse(const char *json, size_t length, identification_result_t *result);
