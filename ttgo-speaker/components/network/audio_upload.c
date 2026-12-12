#include "audio_upload.h"

#include <limits.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include "esp_http_client.h"
#include "esp_random.h"
#include "esp_timer.h"

enum { UPLOAD_DEADLINE_US = 30000000, IO_TIMEOUT_MS = 10000 };

static bool set_remaining_timeout(esp_http_client_handle_t client, int64_t deadline)
{
    const int64_t remaining_ms = (deadline - esp_timer_get_time()) / 1000;
    return remaining_ms > 0 && esp_http_client_set_timeout_ms(client,
        remaining_ms < IO_TIMEOUT_MS ? (int)remaining_ms : IO_TIMEOUT_MS) == ESP_OK;
}

static esp_err_t send_all(esp_http_client_handle_t client, const char *data,
                           int size, int64_t deadline)
{
    while (size > 0) {
        if (!set_remaining_timeout(client, deadline)) return ESP_ERR_TIMEOUT;
        const int sent = esp_http_client_write(client, data, size);
        if (sent <= 0) return ESP_FAIL;
        data += sent;
        size -= sent;
    }
    return ESP_OK;
}

esp_err_t audio_upload(const char *url, const char *path, upload_response_t *response,
                        audio_upload_progress_cb_t progress, void *context)
{
    if (response != NULL) *response = (upload_response_t){0};
    if (url == NULL || path == NULL || response == NULL || strncmp(url, "http://", 7) != 0) {
        return ESP_ERR_INVALID_ARG;
    }
    struct stat info;
    if (stat(path, &info) != 0 || info.st_size < 44 || info.st_size > 2 * 1024 * 1024) {
        return ESP_ERR_INVALID_SIZE;
    }
    FILE *file = fopen(path, "rb");
    if (file == NULL) return ESP_FAIL;
    char boundary[64], content_type[128], prefix[320], suffix[96];
    snprintf(boundary, sizeof(boundary), "ttgo-%08lx%08lx%08lx%08lx",
             (unsigned long)esp_random(), (unsigned long)esp_random(),
             (unsigned long)esp_random(), (unsigned long)esp_random());
    snprintf(content_type, sizeof(content_type), "multipart/form-data; boundary=%s", boundary);
    const int prefix_size = snprintf(prefix, sizeof(prefix),
        "--%s\r\nContent-Disposition: form-data; name=\"file\"; filename=\"recording.wav\"\r\n"
        "Content-Type: audio/wav\r\n\r\n", boundary);
    const int suffix_size = snprintf(suffix, sizeof(suffix), "\r\n--%s--\r\n", boundary);
    const int64_t body_size = prefix_size + info.st_size + suffix_size;
    if (prefix_size < 0 || (size_t)prefix_size >= sizeof(prefix) || suffix_size < 0 ||
        (size_t)suffix_size >= sizeof(suffix) || body_size > INT_MAX) {
        fclose(file);
        return ESP_ERR_INVALID_SIZE;
    }
    const esp_http_client_config_t config = {
        .url = url, .method = HTTP_METHOD_POST, .timeout_ms = IO_TIMEOUT_MS,
        .disable_auto_redirect = true, .buffer_size = 1024, .buffer_size_tx = 512,
    };
    esp_http_client_handle_t client = esp_http_client_init(&config);
    if (client == NULL) {
        fclose(file);
        return ESP_ERR_NO_MEM;
    }
    const int64_t deadline = esp_timer_get_time() + UPLOAD_DEADLINE_US;
    esp_err_t err = esp_http_client_set_header(client, "Content-Type", content_type);
    if (progress != NULL) progress(0, (uint32_t)info.st_size, context);
    if (err == ESP_OK) err = esp_http_client_open(client, (int)body_size);
    if (err == ESP_OK) err = send_all(client, prefix, prefix_size, deadline);
    char buffer[1024];
    off_t remaining = info.st_size;
    while (err == ESP_OK && remaining > 0) {
        const size_t wanted = remaining < (off_t)sizeof(buffer) ? (size_t)remaining : sizeof(buffer);
        const size_t received = fread(buffer, 1, wanted, file);
        if (received != wanted) {
            err = ESP_FAIL;
            break;
        }
        err = send_all(client, buffer, (int)received, deadline);
        remaining -= received;
        if (err == ESP_OK && progress != NULL) {
            progress((uint32_t)(info.st_size - remaining), (uint32_t)info.st_size, context);
        }
    }
    if (fclose(file) != 0 && err == ESP_OK) err = ESP_FAIL;
    if (err == ESP_OK) err = send_all(client, suffix, suffix_size, deadline);
    if (err == ESP_OK) {
        if (!set_remaining_timeout(client, deadline)) err = ESP_ERR_TIMEOUT;
        else if (esp_http_client_fetch_headers(client) < 0) err = ESP_FAIL;
    }
    response->status_code = esp_http_client_get_status_code(client);
    while (err == ESP_OK) {
        if (!set_remaining_timeout(client, deadline)) { err = ESP_ERR_TIMEOUT; break; }
        const size_t available = UPLOAD_RESPONSE_LIMIT - response->body_length;
        char extra;
        const int count = esp_http_client_read(client,
            available != 0 ? response->body + response->body_length : &extra,
            available != 0 ? (int)available : 1);
        if (count < 0) { err = ESP_FAIL; break; }
        if (count == 0) {
            if (!esp_http_client_is_complete_data_received(client)) err = ESP_ERR_INVALID_RESPONSE;
            break;
        }
        if (available == 0) { err = ESP_ERR_INVALID_SIZE; break; }
        response->body_length += (size_t)count;
    }
    response->body[response->body_length] = '\0';
    if (err == ESP_OK && (response->status_code < 200 || response->status_code >= 300)) err = ESP_FAIL;
    esp_http_client_close(client);
    esp_http_client_cleanup(client);
    return err;
}
