#!/bin/bash
# conv.sh : libconv.a, Microsoft's converter of Direct3D 9 shaders (MIT license), with our compiler
cd "$(dirname "$0")/conv"; mkdir -p ../o; for f in ShaderBinary/ShaderBinary.cpp ShaderConv/*.cpp; do o=../o/$(basename $f .cpp).o; [ $o -nt $f ] || ${CROSS-x86_64-w64-mingw32-}g++ -std=gnu++17 -O2 -DNDEBUG -w -fpermissive -fno-exceptions -fno-rtti -include compat/force.h -Icompat -IInc -IShaderConv -c -o $o $f 2>&1 | grep -E "error|undefined" | head -12; done
rm -f ../libconv.a; ${CROSS-x86_64-w64-mingw32-}ar rcs ../libconv.a ../o/{ShaderBinary,ShaderBinaryEx,ShaderConv,context,disasm20,gsconv,psconv,tlvsconv,translator,vsconv}.o; ls -la ../libconv.a
