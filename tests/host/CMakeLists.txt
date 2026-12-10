cmake_minimum_required(VERSION 3.22)
project(ttgo_speaker_host_tests LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

set(AUDIO_FORMAT_DIR "${CMAKE_CURRENT_LIST_DIR}/../../components/audio_format")

add_library(audio_format STATIC
    "${AUDIO_FORMAT_DIR}/wav_header.c"
    "${AUDIO_FORMAT_DIR}/pcm16.c"
)
target_include_directories(audio_format PUBLIC "${AUDIO_FORMAT_DIR}/include")
target_compile_options(audio_format PRIVATE -Wall -Wextra -Werror)

add_executable(wav_header_tests wav_header_test.c)
target_link_libraries(wav_header_tests PRIVATE audio_format)
target_compile_options(wav_header_tests PRIVATE -Wall -Wextra -Werror)

add_executable(pcm16_tests pcm16_test.c)
target_link_libraries(pcm16_tests PRIVATE audio_format)
target_compile_options(pcm16_tests PRIVATE -Wall -Wextra -Werror)

set(RECORDER_DIR "${CMAKE_CURRENT_LIST_DIR}/../../main")
add_library(recorder_session STATIC "${RECORDER_DIR}/recorder_session.c")
target_include_directories(recorder_session PUBLIC
    "${RECORDER_DIR}"
    "${CMAKE_CURRENT_LIST_DIR}/../../components/audio_capture/include"
)
target_compile_options(recorder_session PRIVATE -Wall -Wextra -Werror)

add_executable(recorder_session_tests recorder_session_test.c)
target_link_libraries(recorder_session_tests PRIVATE recorder_session)
target_compile_options(recorder_session_tests PRIVATE -Wall -Wextra -Werror)

add_library(button_debounce STATIC "${RECORDER_DIR}/button_debounce.c")
target_include_directories(button_debounce PUBLIC "${RECORDER_DIR}")
target_compile_options(button_debounce PRIVATE -Wall -Wextra -Werror)
add_executable(button_debounce_tests button_debounce_test.c)
target_link_libraries(button_debounce_tests PRIVATE button_debounce)
target_compile_options(button_debounce_tests PRIVATE -Wall -Wextra -Werror)

enable_testing()
add_test(NAME wav_five_seconds COMMAND wav_header_tests five_seconds)
add_test(NAME wav_empty_and_short COMMAND wav_header_tests empty_and_short)
add_test(NAME wav_buffer_bounds COMMAND wav_header_tests buffer_bounds)
add_test(NAME wav_invalid_inputs COMMAND wav_header_tests invalid_inputs)
add_test(NAME wav_field_limits COMMAND wav_header_tests field_limits)
add_test(NAME pcm16_zero_and_small COMMAND pcm16_tests zero_and_small)
add_test(NAME pcm16_signed_rounding COMMAND pcm16_tests signed_rounding)
add_test(NAME pcm16_saturation COMMAND pcm16_tests saturation)
add_test(NAME pcm16_slot_layout COMMAND pcm16_tests slot_layout)
add_test(NAME pcm16_gain COMMAND pcm16_tests gain)
add_test(NAME session_complete COMMAND recorder_session_tests complete)
add_test(NAME session_terminal_failures COMMAND recorder_session_tests terminal_failures)
add_test(NAME session_invalid_blocks COMMAND recorder_session_tests invalid_blocks)
add_test(NAME session_message_validation COMMAND recorder_session_tests message_validation)
add_test(NAME session_recovery COMMAND recorder_session_tests recovery)
add_test(NAME button_press COMMAND button_debounce_tests press)
add_test(NAME button_bounce COMMAND button_debounce_tests bounce)
add_test(NAME button_held_at_boot COMMAND button_debounce_tests held_at_boot)
add_test(NAME button_wrap COMMAND button_debounce_tests wrap)
