idf_component_register(
    SRCS "identification_result.c"
    INCLUDE_DIRS "include"
    PRIV_REQUIRES espressif__cjson
)
idf_component_get_property(cjson_library espressif__cjson COMPONENT_LIB)
target_compile_definitions(${cjson_library} PRIVATE CJSON_NESTING_LIMIT=16)
