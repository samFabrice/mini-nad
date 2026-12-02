set(CMAKE_SYSTEM_NAME Linux)
set(CMAKE_SYSTEM_PROCESSOR arm)

set(BBB_TOOLCHAIN_DIR "$ENV{HOME}/BBB/toolchain/armv7-eabihf--glibc--stable-2020.08-1")

set(CMAKE_C_COMPILER   "${BBB_TOOLCHAIN_DIR}/bin/arm-buildroot-linux-gnueabihf-gcc")
set(CMAKE_CXX_COMPILER "${BBB_TOOLCHAIN_DIR}/bin/arm-buildroot-linux-gnueabihf-g++")

set(CMAKE_SYSROOT "${BBB_TOOLCHAIN_DIR}/arm-buildroot-linux-gnueabihf/sysroot")

set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
