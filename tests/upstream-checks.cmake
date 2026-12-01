# Load in the pinned NeMo project to inherit its private GGML layout and flags.
add_executable(escutenus-test-retention EXCLUDE_FROM_ALL "${CMAKE_CURRENT_LIST_DIR}/native_retention.cpp")
target_link_libraries(escutenus-test-retention PRIVATE nemo_speech_asr)
