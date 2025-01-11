include_directories(../src/include ${THIRDPARTY_INCLUDES})
link_directories(${CMAKE_CURRENT_BINARY_DIR}/../lib)

file(GLOB EXES "*.c")
foreach(exe_file ${EXES})
  get_filename_component(exe_name ${exe_file} NAME_WE)
  add_executable(${exe_name} ${exe_file})
  target_link_libraries(${exe_name} core ${THIRDPARTY_LIBRARIES} -lm -pthread)
endforeach(exe_file ${EXES})

