function(verify_fixture name expected)
  file(SHA256 "${FIXTURES_DIR}/${name}" actual)
  if(NOT actual STREQUAL expected)
    message(FATAL_ERROR "Wilds fixture ${name}: expected SHA-256 ${expected}, found ${actual}")
  endif()
endfunction()

verify_fixture(CommonHDR.rgba16f 8ab0fb20a2e38f8d26aed72bc85b162ebbeb58046ceccd93219169af74a61540)
verify_fixture(f_v2.bin 829361cba712374632692867ebaf2e4c551f17080295687de4788506c89be257)
