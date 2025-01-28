include_directories(${THIRDPARTY_INCLUDES})
link_directories(${CMAKE_CURRENT_BINARY_DIR}/../lib)

file(GLOB TESTS "*.c")
foreach(t_file ${TESTS})
  get_filename_component(t_name ${t_file} NAME_WE)
  add_executable(${t_name} ${t_file})
  target_link_libraries(${t_name} core ${THIRDPARTY_LIBRARIES} -lm)
  add_test(
    NAME ${t_name}
    COMMAND ${t_name}
    WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})

  # add_test(NAME ${t_name}_memchecked_test
  #   COMMAND valgrind
  #     --error-exitcode=1
  #     --tool=memcheck
  #     --leak-check=full
  #     --errors-for-leak-kinds=definite
  #     --show-leak-kinds=definite $<TARGET_FILE:${t_name}>
  #   WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})
endforeach(t_file ${TESTS})
