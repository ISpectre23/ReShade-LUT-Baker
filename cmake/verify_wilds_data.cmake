function(verify_fixture name expected)
  file(SHA256 "${FIXTURES_DIR}/${name}" actual)
  if(NOT actual STREQUAL expected)
    message(FATAL_ERROR "Wilds fixture ${name}: expected SHA-256 ${expected}, found ${actual}")
  endif()
endfunction()

verify_fixture(CommonHDR.rgba16f 8ab0fb20a2e38f8d26aed72bc85b162ebbeb58046ceccd93219169af74a61540)
verify_fixture(f_v1.bin c854ce3169f1dd0952dc38bef17268a87307b786b0c1a9e4acc2902cb246159c)
