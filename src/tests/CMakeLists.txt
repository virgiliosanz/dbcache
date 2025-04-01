file(GLOB TESTS "*.c")
foreach(t_file ${TESTS})
  get_filename_component(t_name ${t_file} NAME_WE)
  add_executable(${t_name} ${t_file})
  target_link_libraries(${t_name} ${LIB_NAME} ${THIRDPARTY_LIBRARIES})
  add_test(
    NAME ${t_name}
    COMMAND ${t_name}
    WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})

  # add_test(NAME ${t_name}_valgrind
  #   COMMAND valgrind
  #     --error-exitcode=1
  #     --tool=memcheck
  #     --leak-check=full
  #     --track-origins=yes
  #     --errors-for-leak-kinds=definite
  #     --show-leak-kinds=all $<TARGET_FILE:${t_name}>
  #   WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})
endforeach(t_file ${TESTS})
