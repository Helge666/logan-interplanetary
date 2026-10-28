# Third-party dependencies, pinned to exact versions.
include(FetchContent)
set(FETCHCONTENT_QUIET OFF)

if(LOGAN_BUILD_PLUGIN)
    FetchContent_Declare(juce
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 8.0.16-security
        GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(juce)

    if(LOGAN_WEB_UI AND WIN32)
        # WebView2 SDK (statically linked loader). JUCE looks for it in a NuGet-style folder; fetching it here
        # makes the build work without a manual NuGet install. The WebView2 runtime ships with Windows 10/11.
        set(LOGAN_WEBVIEW2_VERSION 1.0.3485.44)
        FetchContent_Declare(webview2
            URL https://www.nuget.org/api/v2/package/Microsoft.Web.WebView2/${LOGAN_WEBVIEW2_VERSION}
            DOWNLOAD_NAME webview2.zip
            SOURCE_DIR ${CMAKE_BINARY_DIR}/nuget/Microsoft.Web.WebView2.${LOGAN_WEBVIEW2_VERSION})
        FetchContent_MakeAvailable(webview2)
        set(JUCE_WEBVIEW2_PACKAGE_LOCATION ${CMAKE_BINARY_DIR}/nuget CACHE INTERNAL "")
    elseif(LOGAN_WEB_UI AND UNIX AND NOT APPLE)
        find_package(PkgConfig REQUIRED)
        pkg_check_modules(LOGAN_WEBKIT QUIET webkit2gtk-4.1)
        if(NOT LOGAN_WEBKIT_FOUND)
            message(WARNING "webkit2gtk-4.1 not found (libwebkit2gtk-4.1-dev): building with the generic editor.")
            set(LOGAN_WEB_UI OFF CACHE BOOL "" FORCE)
        endif()
    endif()
endif()

if(LOGAN_BUILD_TESTS)
    FetchContent_Declare(Catch2
        GIT_REPOSITORY https://github.com/catchorg/Catch2.git
        GIT_TAG v3.16.1
        GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(Catch2)
endif()
