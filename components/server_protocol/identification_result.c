#include "identification_result.h"

#include <string.h>
#include "cJSON.h"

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
    bool ok = cJSON_IsObject(root);
    const cJSON *authenticated = NULL, *matched_user = NULL;
    const cJSON *field = NULL;
    cJSON_ArrayForEach(field, root) {
        if (field->string != NULL && strcmp(field->string, "authenticated") == 0) {
            if (authenticated != NULL) ok = false;
            authenticated = field;
        } else if (field->string != NULL && strcmp(field->string, "matched_user") == 0) {
            if (matched_user != NULL) ok = false;
            matched_user = field;
        }
    }
    while (end != NULL && end < json + length && (*end == ' ' || *end == '\t' || *end == '\r' || *end == '\n')) ++end;
    ok = ok && end == json + length && cJSON_IsBool(authenticated);
    if (ok && cJSON_IsTrue(authenticated)) {
        ok = cJSON_IsString(matched_user) && matched_user->valuestring[0] != '\0' &&
             strlen(matched_user->valuestring) < sizeof(result->matched_user);
        if (ok) {
            for (const unsigned char *p = (const unsigned char *)matched_user->valuestring; *p; ++p) {
                if (*p < 0x20 || *p == 0x7f) ok = false;
            }
        }
        if (ok) {
            result->authenticated = true;
            strcpy(result->matched_user, matched_user->valuestring);
        }
    } else if (ok) {
        ok = cJSON_IsNull(matched_user);
    }
    cJSON_Delete(root);
    return ok;
}
