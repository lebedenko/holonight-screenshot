cmake_minimum_required(VERSION 3.25)
project(HolonightScreenshotVersionCheck LANGUAGES CXX)

string(REGEX MATCH "^([0-9]+\\.[0-9]+)\\.([0-9]+)$" triplet "${EXPECTED_VERSION}")
if(NOT triplet)
  message(FATAL_ERROR "Expected a project version with three components")
endif()
if(CMAKE_MATCH_2 EQUAL 0)
  set(different_patch 1)
else()
  math(EXPR different_patch "${CMAKE_MATCH_2} - 1")
endif()
set(different_version "${CMAKE_MATCH_1}.${different_patch}")

# Check the mismatch before importing the target and constrain both searches to the stage.
unset(HolonightScreenshot_DIR CACHE)
find_package(HolonightScreenshot "${different_version}" CONFIG QUIET
  PATHS "${STAGED_PREFIX}" NO_DEFAULT_PATH)
if(HolonightScreenshot_FOUND)
  message(FATAL_ERROR "The staged package accepted incompatible version ${different_version}")
endif()
find_package(HolonightScreenshot "${EXPECTED_VERSION}" EXACT CONFIG REQUIRED
  PATHS "${STAGED_PREFIX}" NO_DEFAULT_PATH)
if(NOT TARGET HolonightScreenshot::Capture)
  message(FATAL_ERROR "The staged package did not export HolonightScreenshot::Capture")
endif()
