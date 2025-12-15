Please place the ZeroMQ files here:

1. Copy 'zmq.h' to libs/zeromq/include/
2. Copy 'libzmq.lib' (Release x64) to libs/zeromq/lib/
3. Copy 'libzmq.dll' (Release x64) to libs/zeromq/bin/

You can download pre-built binaries or build them using vcpkg.
If you use vcpkg:
vcpkg install zeromq:x64-windows
Then copy the files from vcpkg/installed/x64-windows/ to these folders.
