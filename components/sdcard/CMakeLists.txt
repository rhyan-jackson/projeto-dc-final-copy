# components/sdcard/CMakeLists.txt

idf_component_register(
    SRCS "sdcard.c"
    INCLUDE_DIRS "."
    REQUIRES fatfs sdmmc driver
)
