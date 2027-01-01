# Reading files of other programs; only the editor and the tools have it, a finished game does not call any of this
add_library(vxconvert STATIC EXCLUDE_FROM_ALL ${CMAKE_CURRENT_LIST_DIR}/interchange.cpp ${CMAKE_CURRENT_LIST_DIR}/simple.cpp ${CMAKE_CURRENT_LIST_DIR}/fbx.cpp ${CMAKE_CURRENT_LIST_DIR}/blend.cpp ${CMAKE_CURRENT_LIST_DIR}/shape.cpp ${CMAKE_CURRENT_LIST_DIR}/unity.cpp ${CMAKE_CURRENT_LIST_DIR}/convert.cpp
            ${CMAKE_CURRENT_LIST_DIR}/../../../third_party/ufbx/ufbx.c ${CMAKE_CURRENT_LIST_DIR}/../../../third_party/zstd/zstddeclib.c)
set_target_properties(vxconvert PROPERTIES POSITION_INDEPENDENT_CODE ON)
if(MSVC)
    target_compile_options(vxconvert PRIVATE /O2 /utf-8 $<$<COMPILE_LANGUAGE:C>:/W0>)
    target_compile_options(vxconvert PRIVATE $<$<COMPILE_LANGUAGE:CXX>:/EHsc>)
else()
    target_compile_options(vxconvert PRIVATE -O2 -ffunction-sections -fdata-sections $<$<COMPILE_LANGUAGE:C>:-w> $<$<COMPILE_LANGUAGE:CXX>:-fexceptions>)
endif()
