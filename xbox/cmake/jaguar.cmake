# Code generation for the Xbox One / One S CPU: AMD Jaguar (btver2).
#
# Jaguar has SSE..SSE4.2, AVX (128-bit units), F16C, BMI1, MOVBE, AES,
# PCLMUL, POPCNT and LZCNT, and no AVX2, FMA or BMI2. An AVX2 instruction
# crashes the game with an illegal instruction, so the target is pinned
# exactly; xbox_one_s.h also refuses to compile if AVX2/FMA/BMI2 slip in.
#
# -march=btver2 also sets -mtune=btver2 (Jaguar's scheduling model).
# Use UFC_JAGUAR_FLAGS on every target, game core included, so no object in
# the package is built for a newer CPU.

if(CMAKE_CXX_COMPILER_ID STREQUAL "Clang" AND CMAKE_CXX_COMPILER_FRONTEND_VARIANT STREQUAL "MSVC")
  # clang-cl: pass the GCC-style flags through with /clang:.
  set(UFC_JAGUAR_FLAGS
    /clang:-march=btver2
    /clang:-mno-avx2 /clang:-mno-fma /clang:-mno-bmi2
    /O2
    # Jaguar splits 256-bit AVX into two 128-bit halves: vectorize at 128.
    /clang:-mprefer-vector-width=128)
elseif(CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
  set(UFC_JAGUAR_FLAGS -march=btver2 -mno-avx2 -mno-fma -mno-bmi2 -O2
    -mprefer-vector-width=128)
else()
  message(FATAL_ERROR "Build the Xbox games with clang-cl (-DCMAKE_CXX_COMPILER=clang-cl)")
endif()
