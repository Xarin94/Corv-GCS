# People and vehicles in the FPV picture, and where they stand on the ground
add_library(corv_detect STATIC
    ObjectDetector.h ObjectDetector.cpp
    ContactTracker.h ContactTracker.cpp
    ScreenGraphics.h ScreenGraphics.cpp
)
target_include_directories(corv_detect PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/..)
target_link_libraries(corv_detect PUBLIC corv_scene corv_core Qt6::Core)

# ncnn (BSD 3-clause) runs the network, on the GPU through Vulkan or on the CPU: optional,
# as FFmpeg. NCNN_ROOT has include/ncnn, lib and, on Windows, bin/ncnn.dll. The networks are
# not part of the program: ObjectDetector reads them from the data folder.
set(NCNN_ROOT "$ENV{NCNN_ROOT}" CACHE PATH "ncnn (include/, lib/) for the detection of people and vehicles")
set(CORV_NCNN "")
if(NCNN_ROOT)
    find_path(CORV_NCNN_INCLUDE ncnn/net.h PATHS ${NCNN_ROOT}/include NO_DEFAULT_PATH NO_CMAKE_FIND_ROOT_PATH)
    find_library(CORV_NCNN_LIB NAMES ncnn PATHS ${NCNN_ROOT}/lib NO_DEFAULT_PATH NO_CMAKE_FIND_ROOT_PATH)
    if(CORV_NCNN_INCLUDE AND CORV_NCNN_LIB)
        target_include_directories(corv_detect SYSTEM PRIVATE ${CORV_NCNN_INCLUDE} ${CORV_NCNN_INCLUDE}/ncnn)
        target_link_libraries(corv_detect PRIVATE ${CORV_NCNN_LIB})
        target_compile_definitions(corv_detect PRIVATE CORV_HAVE_NCNN)
        # The OpenMP ncnn runs on, to set the priority of its threads
        find_package(OpenMP COMPONENTS CXX)
        if(OpenMP_CXX_FOUND)
            target_link_libraries(corv_detect PRIVATE OpenMP::OpenMP_CXX)
        endif()
        set(CORV_NCNN "${NCNN_ROOT}")
    endif()
endif()
if(CORV_NCNN)
    message(STATUS "People and vehicles: ncnn in ${CORV_NCNN}")
else()
    message(STATUS "ncnn not found: built without the detection of people and vehicles")
endif()
