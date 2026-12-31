add_executable(
  test_frame_builder test_frame_builder.cc
                     ${PROJECT_SOURCE_DIR}/src/EDM4hepFrameBuilder.cc)
target_link_libraries(test_frame_builder ${ROOT_LIBRARIES} podio::podioRootIO
                      EDM4HEP::edm4hep EDM4HEP::edm4hepDict)
add_test(NAME frame_builder COMMAND test_frame_builder)
