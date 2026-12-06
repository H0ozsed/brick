// Copyright (c) 2026 Ethaniel. MIT License, see LICENSE.
//
// Brick's mesh fragment shader: glossy plastic. evan's vertex format has no
// normal, so the face normal comes from the screen-space derivatives of the
// world position (flat shading, which suits bricks). Vertex colours are sRGB
// and converted to linear before lighting, so the swapchain's sRGB encoding
// does not wash them out.
#version 450

layout(location = 0) in vec3 fragColor;
layout(location = 1) in vec3 fragWorld;
layout(location = 2) in vec3 fragEye;
layout(location = 3) in vec2 fragFlags;

layout(location = 0) out vec4 outColor;

void main()
{
    vec3 base = pow(fragColor, vec3(2.2));

    // Sky and other unlit surfaces.
    if (fragFlags.x > 0.5) {
        outColor = vec4(base, 1.0);
        return;
    }

    vec3 normal = normalize(cross(dFdx(fragWorld), dFdy(fragWorld)));
    vec3 toEye  = normalize(fragEye - fragWorld);
    if (dot(normal, toEye) < 0.0) {
        normal = -normal;
    }

    vec3 sun      = normalize(vec3(-0.35, 0.85, 0.55));
    float diffuse = max(dot(normal, sun), 0.0);

    // Sky above, warm ground bounce below.
    float up       = 0.5 + 0.5 * normal.y;
    vec3 ambient   = mix(vec3(0.20, 0.16, 0.14), vec3(0.42, 0.50, 0.66), up);
    vec3 sunColour = vec3(1.0, 0.94, 0.82);

    vec3 halfway   = normalize(sun + toEye);
    float specular = pow(max(dot(normal, halfway), 0.0), 90.0) * 0.3;
    float rim      = pow(1.0 - max(dot(normal, toEye), 0.0), 4.0) * 0.12;

    vec3 colour = base * (ambient + diffuse * sunColour * 1.05)
        + specular * sunColour + rim;

    // Ghost bricks (flag y) shimmer slightly brighter.
    colour += fragFlags.y * 0.08;

    outColor = vec4(colour, 1.0);
}
