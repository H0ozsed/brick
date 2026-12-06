// Copyright (c) 2026 Ethaniel. MIT License, see LICENSE.
//
// Brick's mesh vertex shader. Same inputs and uniform block as the mesh
// shader of evan's examples (the per-object model matrix arrives as instance
// data), plus the world position and the eye position for the lighting of
// mesh.frag. The texture coordinates carry flags: x is the material code of mesh.frag.
#version 450
#extension GL_EXT_multiview : require

struct ViewUniform {
    mat4 view;
    mat4 proj;
};

layout(binding = 0, std140) uniform UBO {
    mat4 model;
    ViewUniform views[2];
} ubo;

layout(location = 0) in vec3 inPosition;
layout(location = 1) in vec3 inColor;
layout(location = 2) in vec2 inFlags;
layout(location = 3) in vec4 inModel0;
layout(location = 4) in vec4 inModel1;
layout(location = 5) in vec4 inModel2;
layout(location = 6) in vec4 inModel3;

layout(location = 0) out vec3 fragColor;
layout(location = 1) out vec3 fragWorld;
layout(location = 2) out vec3 fragEye;
layout(location = 3) out vec2 fragFlags;
layout(location = 4) out vec3 fragLocal;   // object space, for patterns

void main()
{
    ViewUniform view   = ubo.views[gl_ViewIndex];
    mat4 instanceModel = mat4(inModel0, inModel1, inModel2, inModel3);
    vec4 world         = ubo.model * instanceModel * vec4(inPosition, 1.0);

    gl_Position = view.proj * view.view * world;
    fragColor   = inColor;
    fragWorld   = world.xyz;
    fragEye     = inverse(view.view)[3].xyz;
    fragFlags   = inFlags;
    fragLocal   = inPosition;
}
