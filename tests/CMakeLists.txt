add_executable(
  test_frame_builder test_frame_builder.cc
                     ${PROJECT_SOURCE_DIR}/src/EDM4hepFrameBuilder.cc)
target_link_libraries(test_frame_builder ${ROOT_LIBRARIES} podio::podioRootIO
                      EDM4HEP::edm4hep EDM4HEP::edm4hepDict)
add_test(NAME frame_builder COMMAND test_frame_builder)

# Converter between podio ROOT files and Arrow IPC streams, for the CI checks of
# the Arrow backends
if(Arrow_FOUND AND TARGET podio::podioArrow)
  add_executable(arrow_ipc_convert arrow_ipc_convert.cc)
  target_link_libraries(arrow_ipc_convert podio::podioArrow podio::podioRootIO
                        EDM4HEP::edm4hep Arrow::arrow_shared)
endif()
