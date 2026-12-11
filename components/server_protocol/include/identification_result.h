#pragma once

#include <stdbool.h>
#include <stddef.h>

enum { MATCHED_USER_CAPACITY = 129 };
typedef struct {
    bool authenticated;
    char matched_user[MATCHED_USER_CAPACITY];
    bool has_score;
    double score; /* Highest similarity; never used to override authenticated. */
} identification_result_t;

/** Parse the decision/name and optional best similarity. Missing/empty
 * similarities leave has_score false. False means invalid response, not an
 * authentication rejection. Output is cleared on error. */
bool identification_result_parse(const char *json, size_t length, identification_result_t *result);
