# components/dht20/CMakeLists.txt

idf_component_register(
    SRCS "dht20.c"
    INCLUDE_DIRS "." "../../include"
    REQUIRES driver logger led
)
