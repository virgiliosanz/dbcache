include_directories(../src/include ${THIRDPARTY_INCLUDES})
link_directories(${CMAKE_CURRENT_BINARY_DIR}/../lib)

file(GLOB TESTS "*.c")
foreach(t_file ${TESTS})
  get_filename_component(T_NAME ${t_file} NAME_WE)
  add_executable(${T_NAME} ${t_file})
  target_link_libraries(${T_NAME} core ${THIRDPARTY_LIBRARIES} -lm)
  # add_test(NAME ${T_NAME} COMMAND ${T_NAME} )
  add_test(NAME ${T_NAME} COMMAND ${T_NAME} WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})
endforeach(t_file ${TESTS})

