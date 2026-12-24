// OpenGL 4.1 on the Mac, WebGL 2 (OpenGL ES 3.0) in the browser. The shaders are written for
// the former; glslSource() adapts their first line for the latter.
#pragma once
#include <string>
#ifdef __EMSCRIPTEN__
#include <GLES3/gl3.h>
#else
#include <OpenGL/gl3.h>
#endif

inline std::string glslSource(std::string s) {
#ifdef __EMSCRIPTEN__
    const std::string from = "#version 410 core";
    size_t p = s.find(from);
    if (p != std::string::npos)
        s.replace(p, from.size(), "#version 300 es\nprecision highp float; precision highp int; precision highp sampler2D;"
                                  " precision highp sampler3D; precision highp sampler2DShadow;\n");
#endif
    return s;
}
