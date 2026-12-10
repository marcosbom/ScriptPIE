cmake_minimum_required(VERSION 3.21)
project(FunNovas LANGUAGES C)

add_library(FunNovas SHARED FunNovas.c)
set_target_properties(FunNovas PROPERTIES PREFIX "" C_STANDARD 99 RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}")
configure_file(Teste_SPX.spie Teste_SPX.spie COPYONLY)
install(TARGETS FunNovas RUNTIME DESTINATION Library)
install(FILES FunNovas.spx DESTINATION Library)
