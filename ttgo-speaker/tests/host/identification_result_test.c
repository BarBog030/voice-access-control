#include "identification_result.h"
#include <stdio.h>
#include <string.h>
#include <math.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "Failed at line %d: %s\n", __LINE__, #x); return 1; } } while (0)
int main(void)
{
    identification_result_t result;
    const char *short_speech = "{\"detail\":\"Audio is too short. Minimum duration is 3.0 seconds.\"}";
    CHECK(identification_error_is_short_speech(short_speech, strlen(short_speech)));
    CHECK(!identification_result_parse(short_speech, strlen(short_speech), &result));
    const char *different_duration = "{\"detail\":\"Audio is too short. Minimum duration is 4.5 seconds.\"}";
    CHECK(identification_error_is_short_speech(different_duration, strlen(different_duration)));
    const char *not_short_speech[] = {
        "{}", "null", "{\"detail\":\"Unable to decode audio\"}",
        "{\"detail\":\"Audio processing failed\"}", "{\"detail\":400}",
        "{\"detail\":\"Audio is too short. Minimum duration is 0 seconds.\"}",
        "{\"detail\":\"Audio is too short. Minimum duration is inf seconds.\"}",
        "{\"detail\":\"Audio is too short. Minimum duration is 3.0 seconds.\",\"detail\":\"other\"}",
        "{\"detail\":\"Audio is too short. Minimum duration is 3.0 seconds.\\u0000suffix\"}",
        "{\"detail\":\"Audio is too short. Minimum duration is 3.0 seconds.\"} trailing",
    };
    for (size_t i = 0; i < sizeof(not_short_speech) / sizeof(*not_short_speech); ++i) {
        CHECK(!identification_error_is_short_speech(not_short_speech[i], strlen(not_short_speech[i])));
    }
    CHECK(!identification_error_is_short_speech(NULL, 0));
    const char *accepted = "{\"authenticated\":true,\"matched_user\":\"Bartłomiej\",\"similarities\":[]}";
    CHECK(identification_result_parse(accepted, strlen(accepted), &result));
    CHECK(result.authenticated && strcmp(result.matched_user, "Bartłomiej") == 0);
    CHECK(!result.has_score);
    const char *scored_acceptance = "{\"authenticated\":true,\"matched_user\":\"barbog\","
        "\"similarities\":[{\"similarity\":0.555},{\"similarity\":0.557},{\"similarity\":0.21}]}";
    CHECK(identification_result_parse(scored_acceptance, strlen(scored_acceptance), &result));
    CHECK(result.authenticated && result.has_score && fabs(result.score - 0.557) < 1e-12);
    CHECK(strcmp(result.matched_user, "barbog") == 0);
    const char *scored_rejection = "{\"authenticated\":false,\"matched_user\":null,"
        "\"similarities\":[{\"similarity\":0.53},{\"similarity\":0.539},{\"similarity\":0.45}]}";
    CHECK(identification_result_parse(scored_rejection, strlen(scored_rejection), &result));
    CHECK(!result.authenticated && result.has_score && fabs(result.score - 0.539) < 1e-12);
    const char *negative = "{\"authenticated\":false,\"matched_user\":null,"
        "\"similarities\":[{\"similarity\":-0.9},{\"similarity\":-0.25}]}";
    CHECK(identification_result_parse(negative, strlen(negative), &result));
    CHECK(result.has_score && result.score == -0.25);
    /* No local threshold: an accepted response remains accepted even with a
     * low score, e.g. if server policy changes. */
    const char *server_decision = "{\"authenticated\":true,\"matched_user\":\"barbog\","
        "\"similarities\":[{\"similarity\":0}]}";
    CHECK(identification_result_parse(server_decision, strlen(server_decision), &result));
    CHECK(result.authenticated && result.has_score && result.score == 0);
    const char *roundoff = "{\"authenticated\":true,\"matched_user\":\"barbog\","
        "\"similarities\":[{\"similarity\":1.0000001}]}";
    CHECK(identification_result_parse(roundoff, strlen(roundoff), &result));
    CHECK(result.authenticated && result.has_score);
    CHECK(identification_result_parse(accepted, strlen(accepted), &result));
    CHECK(!result.has_score && result.score == 0);
    const char *rejected = "{\"authenticated\":false,\"matched_user\":null} \r\n";
    CHECK(identification_result_parse(rejected, strlen(rejected), &result));
    CHECK(!result.authenticated && result.matched_user[0] == 0);
    CHECK(!result.has_score && result.score == 0);
    const char *invalid[] = {
        "{}", "[]", "null", "{", "{\"authenticated\":1,\"matched_user\":null}",
        "{\"authenticated\":true,\"matched_user\":null}",
        "{\"authenticated\":true,\"matched_user\":\"\"}",
        "{\"authenticated\":false,\"matched_user\":\"Bart\"}",
        "{\"authenticated\":false}",
        "{\"authenticated\":false,\"authenticated\":true,\"matched_user\":\"Bart\"}",
        "{\"authenticated\":false,\"matched_user\":null} trailing",
        "{\"authenticated\":true,\"matched_user\":\"Bart\\n\"}",
        "{\"authenticated\":true,\"matched_user\":\"Bart\\u0000suffix\"}",
        "{\"authenticated\":false,\"matched_user\":null,\"similarities\":null}",
        "{\"authenticated\":false,\"matched_user\":null,\"similarities\":{}}",
        "{\"authenticated\":false,\"matched_user\":null,\"similarities\":[],\"similarities\":[]}",
        "{\"authenticated\":false,\"matched_user\":null,\"similarities\":[5]}",
        "{\"authenticated\":false,\"matched_user\":null,\"similarities\":[{}]}",
        "{\"authenticated\":false,\"matched_user\":null,\"similarities\":[{\"similarity\":\"0.5\"}]}",
        "{\"authenticated\":false,\"matched_user\":null,\"similarities\":[{\"similarity\":true}]}",
        "{\"authenticated\":false,\"matched_user\":null,\"similarities\":[{\"similarity\":1e999}]}",
        "{\"authenticated\":false,\"matched_user\":null,\"similarities\":[{\"similarity\":1.1}]}",
        "{\"authenticated\":false,\"matched_user\":null,\"similarities\":[{\"similarity\":-1.1}]}",
        "{\"authenticated\":false,\"matched_user\":null,\"similarities\":[{\"similarity\":0.2,\"similarity\":0.3}]}",
        "{\"authenticated\":true,\"matched_user\":\"barbog\",\"similarities\":[{\"similarity\":0.7},{}]}",
    };
    for (size_t i = 0; i < sizeof(invalid)/sizeof(*invalid); ++i) {
        memset(&result, 0xff, sizeof(result));
        CHECK(!identification_result_parse(invalid[i], strlen(invalid[i]), &result));
        CHECK(!result.authenticated && result.matched_user[0] == 0);
        CHECK(!result.has_score && result.score == 0);
    }
    char deep[100];
    memset(deep, '[', 40); memset(deep + 40, ']', 40);
    CHECK(!identification_result_parse(deep, 80, &result));
    char long_name[256];
    memset(long_name, 'a', sizeof(long_name));
    char json[512];
    int size = snprintf(json, sizeof(json), "{\"authenticated\":true,\"matched_user\":\"%.*s\"}", 200, long_name);
    CHECK(!identification_result_parse(json, (size_t)size, &result));
    return 0;
}
