cmake_minimum_required(VERSION 3.21)
project(GenshinFpsTray VERSION 2.1.0 LANGUAGES CXX RC)

add_executable(GenshinFpsTray WIN32
    src/main.cpp
    resources/app.rc
)

add_executable(GenshinFpsDiagnostic WIN32
    src/diagnostic.cpp
    resources/app.rc
)


target_compile_features(GenshinFpsTray PRIVATE cxx_std_20)
target_compile_definitions(GenshinFpsTray PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX APP_VERSION=L\"${PROJECT_VERSION}\")
target_link_libraries(GenshinFpsTray PRIVATE advapi32 comdlg32 dwmapi)
target_compile_features(GenshinFpsDiagnostic PRIVATE cxx_std_20)
target_compile_definitions(GenshinFpsDiagnostic PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)

if(MSVC)
    target_compile_options(GenshinFpsTray PRIVATE /W4 /permissive- /utf-8)
    target_compile_options(GenshinFpsDiagnostic PRIVATE /W4 /permissive- /utf-8)
else()
    target_compile_options(GenshinFpsTray PRIVATE -Wall -Wextra -Wpedantic)
    target_compile_options(GenshinFpsDiagnostic PRIVATE -Wall -Wextra -Wpedantic)
endif()
