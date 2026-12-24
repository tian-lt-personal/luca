set(lexer_source "${CMAKE_CURRENT_BINARY_DIR}/lexer.cpp")
set(lexer_depfile "${CMAKE_CURRENT_BINARY_DIR}/lexer.d")
file(RELATIVE_PATH lexer_input "${CMAKE_CURRENT_BINARY_DIR}" "${CMAKE_CURRENT_SOURCE_DIR}/lexer.re")

add_custom_command(
  OUTPUT "${lexer_source}"
  COMMAND "$<TARGET_FILE:luca::re2c>"
          -W -Werror --no-generation-date
          --depfile lexer.d
          -o lexer.cpp "${lexer_input}"
  DEPENDS luca::re2c "${CMAKE_CURRENT_SOURCE_DIR}/lexer.re"
  DEPFILE "${lexer_depfile}"
  WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}"
  COMMENT "Generating lexer.cpp with re2c"
  VERBATIM
)

add_library(luca STATIC ast.hpp diag.hpp diag.cpp dump.hpp dump.cpp emit.hpp emit_v.cpp ir.hpp ir.cpp lexer.hpp parser.hpp parser.cpp utils.hpp "${lexer_source}")
target_compile_features(luca PUBLIC cxx_std_23)
target_include_directories(luca PUBLIC "${PROJECT_SOURCE_DIR}")
