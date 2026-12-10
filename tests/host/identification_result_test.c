#include "identification_result.h"
#include <stdio.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "Failed at line %d: %s\n", __LINE__, #x); return 1; } } while (0)
int main(void)
{
    identification_result_t result;
    const char *accepted = "{\"authenticated\":true,\"matched_user\":\"Bartłomiej\",\"similarities\":[]}";
    CHECK(identification_result_parse(accepted, strlen(accepted), &result));
    CHECK(result.authenticated && strcmp(result.matched_user, "Bartłomiej") == 0);
    const char *rejected = "{\"authenticated\":false,\"matched_user\":null} \r\n";
    CHECK(identification_result_parse(rejected, strlen(rejected), &result));
    CHECK(!result.authenticated && result.matched_user[0] == 0);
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
    };
    for (size_t i = 0; i < sizeof(invalid)/sizeof(*invalid); ++i) {
        memset(&result, 0xff, sizeof(result));
        CHECK(!identification_result_parse(invalid[i], strlen(invalid[i]), &result));
        CHECK(!result.authenticated && result.matched_user[0] == 0);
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
