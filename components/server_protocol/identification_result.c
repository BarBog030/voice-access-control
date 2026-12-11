#include "identification_result.h"

#include <string.h>
#include <math.h>
#include "cJSON.h"

static bool parse_score(const cJSON *similarities, identification_result_t *result)
{
    if (similarities == NULL) return true;
    if (!cJSON_IsArray(similarities)) return false;
    const cJSON *entry = NULL;
    cJSON_ArrayForEach(entry, similarities) {
        if (!cJSON_IsObject(entry)) return false;
        const cJSON *score = NULL, *field = NULL;
        cJSON_ArrayForEach(field, entry) {
            if (field->string != NULL && strcmp(field->string, "similarity") == 0) {
                if (score != NULL) return false;
                score = field;
            }
        }
        /* Permit floating-point roundoff at the cosine bounds. */
        if (!cJSON_IsNumber(score) || !isfinite(score->valuedouble) ||
            fabs(score->valuedouble) > 1.000001) return false;
        if (!result->has_score || score->valuedouble > result->score) {
            result->score = score->valuedouble;
            result->has_score = true;
        }
    }
    return true;
}

bool identification_result_parse(const char *json, size_t length, identification_result_t *result)
{
    if (result == NULL) return false;
    *result = (identification_result_t){0};
    if (json == NULL || length == 0 || memchr(json, '\0', length) != NULL) return false;
    /* cJSON strings use NUL termination; reject encoded NUL to prevent a
     * displayed name from silently losing its suffix after decoding. */
    for (size_t i = 0; i + 6 <= length; ++i) {
        if (memcmp(json + i, "\\u0000", 6) == 0) return false;
    }
    const char *end = NULL;
    cJSON *root = cJSON_ParseWithLengthOpts(json, length, &end, false);
    if (root == NULL) return false;
    identification_result_t parsed = {0};
    bool ok = cJSON_IsObject(root);
    const cJSON *authenticated = NULL, *matched_user = NULL, *similarities = NULL;
    const cJSON *field = NULL;
    cJSON_ArrayForEach(field, root) {
        if (field->string != NULL && strcmp(field->string, "authenticated") == 0) {
            if (authenticated != NULL) ok = false;
            authenticated = field;
        } else if (field->string != NULL && strcmp(field->string, "matched_user") == 0) {
            if (matched_user != NULL) ok = false;
            matched_user = field;
        } else if (field->string != NULL && strcmp(field->string, "similarities") == 0) {
            if (similarities != NULL) ok = false;
            similarities = field;
        }
    }
    while (end != NULL && end < json + length && (*end == ' ' || *end == '\t' || *end == '\r' || *end == '\n')) ++end;
    ok = ok && end == json + length && cJSON_IsBool(authenticated);
    if (ok && cJSON_IsTrue(authenticated)) {
        ok = cJSON_IsString(matched_user) && matched_user->valuestring[0] != '\0' &&
            strlen(matched_user->valuestring) < sizeof(parsed.matched_user);
        if (ok) {
            for (const unsigned char *p = (const unsigned char *)matched_user->valuestring; *p; ++p) {
                if (*p < 0x20 || *p == 0x7f) ok = false;
            }
        }
        if (ok) {
            parsed.authenticated = true;
            strcpy(parsed.matched_user, matched_user->valuestring);
        }
    } else if (ok) {
        ok = cJSON_IsNull(matched_user);
    }
    if (ok) ok = parse_score(similarities, &parsed);
    if (ok) *result = parsed;
    cJSON_Delete(root);
    return ok;
}
