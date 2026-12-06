cmake_minimum_required(VERSION 3.22)
project(ttgo_speaker_host_tests LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

set(AUDIO_FORMAT_DIR "${CMAKE_CURRENT_LIST_DIR}/../../components/audio_format")

add_library(audio_format STATIC "${AUDIO_FORMAT_DIR}/wav_header.c")
target_include_directories(audio_format PUBLIC "${AUDIO_FORMAT_DIR}/include")
target_compile_options(audio_format PRIVATE -Wall -Wextra -Werror)

add_executable(wav_header_tests wav_header_test.c)
target_link_libraries(wav_header_tests PRIVATE audio_format)
target_compile_options(wav_header_tests PRIVATE -Wall -Wextra -Werror)

enable_testing()
add_test(NAME wav_five_seconds COMMAND wav_header_tests five_seconds)
add_test(NAME wav_empty_and_short COMMAND wav_header_tests empty_and_short)
add_test(NAME wav_buffer_bounds COMMAND wav_header_tests buffer_bounds)
add_test(NAME wav_invalid_inputs COMMAND wav_header_tests invalid_inputs)
add_test(NAME wav_field_limits COMMAND wav_header_tests field_limits)
