# Configure lit for the SRF3 driver regressions.

configure_lit_site_cfg(
  "${CMAKE_CURRENT_SOURCE_DIR}/lit.site.cfg.py.in"
  "${CMAKE_CURRENT_BINARY_DIR}/lit.site.cfg.py"
  MAIN_CONFIG "${CMAKE_CURRENT_SOURCE_DIR}/lit.cfg.py"
)

add_lit_testsuite(check-srf3 "Running the SRF3 driver regression tests"
  "${CMAKE_CURRENT_BINARY_DIR}"
  DEPENDS srf3-driver FileCheck count not
)
