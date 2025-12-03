# components/sdcard/CMakeLists.txt

idf_component_register(
    SRCS "sdcard.c" "sdservice.c"
    INCLUDE_DIRS "." "../../include/"
    REQUIRES fatfs sdmmc driver cjson led
)
