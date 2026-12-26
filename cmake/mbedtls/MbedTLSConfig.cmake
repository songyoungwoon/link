# Bridge the bundled, unmodified Mbed TLS targets into libSRTP's package lookup.
set(MbedTLS_FOUND TRUE)
set(MbedTLS_VERSION 3.6.5)
set(MBEDTLS_INCLUDE_DIRS "${CMAKE_CURRENT_LIST_DIR}/../../third_party/mbedtls/include")
set(MBEDTLS_LIBRARIES MbedTLS::MbedTLS MbedTLS::MbedX509 MbedTLS::MbedCrypto)
