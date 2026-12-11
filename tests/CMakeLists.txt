add_executable(test_queue test_queue.cpp)
target_link_libraries(test_queue PRIVATE checksum_core)
add_test(NAME test_queue COMMAND test_queue)

add_executable(test_sha256 test_sha256.cpp)
target_link_libraries(test_sha256 PRIVATE checksum_core)
add_test(NAME test_sha256 COMMAND test_sha256)

add_executable(test_pipeline test_pipeline.cpp)
target_link_libraries(test_pipeline PRIVATE checksum_core)
add_test(NAME test_pipeline COMMAND test_pipeline $<TARGET_FILE:tree_checksum>)
