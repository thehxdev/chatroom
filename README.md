# Chatroom
This is my private chat server, client and protocol implementation for my university
computer networks class. It's compiled and tested on Linux; You may not be able to build
it on other operating systems like Windows as it depends on unix-like system calls.

## Build
First build `libev` library inside `third-party/libev` directory.
```bash
cd ./third-party/libev

# install libev to project's root directory under `libev/` directory
./configure --prefix=$PWD/../../libev
make install -j$(nproc)

# go back to project's root directory
cd ../..
```
Then configure and build with CMake.
```bash
mkdir -p ./build/
cmake --fresh -B ./build/
cmake --build ./build/
```
