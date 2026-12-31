# Converter between podio ROOT files and Arrow IPC streams, for the CI checks of
# the Arrow backends
if(Arrow_FOUND AND TARGET podio::podioArrow)
  add_executable(arrow_ipc_convert arrow_ipc_convert.cc)
  target_link_libraries(arrow_ipc_convert podio::podioArrow podio::podioRootIO
                        EDM4HEP::edm4hep Arrow::arrow_shared)
endif()
