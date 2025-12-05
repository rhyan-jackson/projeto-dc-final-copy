# components/cryptoservice/CMakeLists.txt

idf_component_register(
    SRCS "cryptoservice.c"
    INCLUDE_DIRS "." "../../include"
    REQUIRES efuse mbedtls
)
