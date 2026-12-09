# Configure small SRF4 transformation and Fibonacci execution tests.
find_program(SRF4_WAT2WASM_EXECUTABLE NAMES wat2wasm)

configure_lit_site_cfg(
  "${CMAKE_CURRENT_SOURCE_DIR}/lit.site.cfg.py.in"
  "${CMAKE_CURRENT_BINARY_DIR}/lit.site.cfg.py"
  MAIN_CONFIG "${CMAKE_CURRENT_SOURCE_DIR}/lit.cfg.py"
)
add_lit_testsuite(check-srf4 "Running the SRF4 Fibonacci tests"
  "${CMAKE_CURRENT_BINARY_DIR}"
  DEPENDS srf4-driver srf3-driver jit-calc-opt FileCheck count not
)
