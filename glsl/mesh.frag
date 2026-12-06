// Copyright (c) 2026 Ethaniel. MIT License, see LICENSE.
//
// Brick's mesh fragment shader. evan's vertex format has no normal, so the
// face normal comes from the screen-space derivatives of the world position
// (flat shading). Vertex colours are sRGB and converted to linear before
// lighting, so the swapchain's sRGB encoding does not wash them out.
//
// flags.x is a material code. 0 is the glossy plastic of the bricks and 1 is
// unlit (sky, plan lines): the brick workshop only writes these two, so it
// looks exactly as before. Brick Chantier (src/bim/) writes the codes of
// bim::Look: concrete, blockwork, brick, timber, slate, glass, plaster,
// ghost, grass, clay tiles, steel, metal, cladding, insulation and the
// hatched cut of the plan view. Patterns are drawn from the object-space
// position, in metres, so they stay put when the view moves the building.
#version 450

layout(location = 0) in vec3 fragColor;
layout(location = 1) in vec3 fragWorld;
layout(location = 2) in vec3 fragEye;
layout(location = 3) in vec2 fragFlags;
layout(location = 4) in vec3 fragLocal;

layout(location = 0) out vec4 outColor;

float hash(vec2 p)
{
    return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453);
}

float noise(vec2 p)
{
    vec2 i = floor(p);
    vec2 f = fract(p);
    f      = f * f * (3.0 - 2.0 * f);
    return mix(mix(hash(i), hash(i + vec2(1, 0)), f.x),
               mix(hash(i + vec2(0, 1)), hash(i + vec2(1, 1)), f.x), f.y);
}

// Coursed units (blocks, bricks): joints darker or lighter, a tint per unit.
vec3 coursed(vec3 base, vec2 uv, vec2 unit, float joint, float jointShade,
             float spread)
{
    float row  = floor(uv.y / unit.y);
    float x    = uv.x / unit.x + 0.5 * mod(row, 2.0);
    vec2 cell  = vec2(floor(x), row);
    vec2 f     = vec2(fract(x) * unit.x, fract(uv.y / unit.y) * unit.y);
    float j    = step(f.x, joint) + step(f.y, joint);
    float tint = 1.0 - spread + 2.0 * spread * hash(cell);
    return j > 0.0 ? base * jointShade : base * tint;
}

void main()
{
    vec3 base = pow(fragColor, vec3(2.2));
    int code  = int(fragFlags.x + 0.5);

    // Sky and other unlit surfaces.
    if (code == 1) {
        outColor = vec4(base, 1.0);
        return;
    }

    // Object-space normal, to lay the patterns on the faces.
    vec3 p       = fragLocal;
    vec3 nl      = normalize(cross(dFdx(fragLocal), dFdy(fragLocal)));
    vec3 an      = abs(nl);
    bool top     = an.y > an.x && an.y > an.z;
    vec2 uv      = top ? p.xz : (an.x > an.z ? vec2(p.z, p.y) : vec2(p.x, p.y));
    // On a slope, the direction that runs down it.
    float across = an.z > an.x ? p.x : p.z;
    float down   = an.z > an.x ? p.z : p.x;

    if (code == 16) {
        // Cut wall of the plan view: hatched poché.
        float h = fract((p.x + p.z) / 0.07);
        vec3 ink = pow(vec3(0.11, 0.165, 0.18), vec3(2.2));
        outColor = vec4(h < 0.38 ? ink : pow(vec3(0.91, 0.89, 0.85), vec3(2.2)), 1.0);
        return;
    }
    if (code == 7 || code == 9) {
        // Glass and ghosts: screen-door transparency in an opaque pass.
        ivec2 pixel = ivec2(gl_FragCoord.xy);
        if (code == 7 && ((pixel.x + pixel.y) & 1) == 0) {
            discard;
        }
        if (code == 9 && ((pixel.x & 1) == 1 || (pixel.y & 1) == 1)) {
            discard;
        }
    }

    if (code == 2) {            // concrete: soft value noise, form-tie holes
        base *= 0.97 + 0.06 * noise(uv / 0.4);
        if (!top) {
            vec2 tie = abs(fract(uv / vec2(1.2, 0.6) + 0.5) - 0.5) * vec2(1.2, 0.6);
            if (length(tie) < 0.014) {
                base *= 0.6;
            }
        }
    } else if (code == 3) {     // blockwork, 50 x 20 cm, 1 cm joints
        base = top ? base * (0.97 + 0.04 * noise(uv / 0.1))
                   : coursed(base, uv, vec2(0.50, 0.20), 0.01, 0.75, 0.04);
    } else if (code == 4) {     // brick, 22 x 6.5 cm, light joints
        base = top ? base : coursed(base, uv, vec2(0.22, 0.065), 0.01,
                                    1.0, 0.07);
        if (!top) {
            float row = floor(uv.y / 0.065);
            vec2 f = vec2(fract(uv.x / 0.22 + 0.5 * mod(row, 2.0)) * 0.22,
                          fract(uv.y / 0.065) * 0.065);
            if (f.x < 0.01 || f.y < 0.01) {
                base = pow(vec3(0.85, 0.83, 0.78), vec3(2.2));
            }
        }
    } else if (code == 5) {     // timber: boards of 14 cm, grain
        vec2 w     = top ? uv : uv.yx;
        float lane = floor(w.y / 0.14);
        float edge = fract(w.y / 0.14);
        float grain = sin((w.x + hash(vec2(lane, 3.0)) * 7.0) * 9.0
                          + sin(w.y * 60.0) * 0.8);
        base *= (0.94 + 0.12 * hash(vec2(lane, 1.0))) * (0.97 + 0.03 * grain);
        if (edge < 0.04) {
            base *= 0.8;
        }
    } else if (code == 6) {     // slate: courses of 20 cm, staggered
        float row = floor(down / 0.20);
        float x   = across / 0.25 + 0.5 * mod(row, 2.0);
        float f   = fract(down / 0.20);
        base *= (0.92 + 0.1 * hash(vec2(floor(x), row))) * (0.75 + 0.25 * f);
        if (fract(x) < 0.03) {
            base *= 0.7;
        }
    } else if (code == 8) {     // plaster, render: very fine grain
        base *= 0.985 + 0.03 * noise(uv / 0.02);
    } else if (code == 9) {     // ghost: to do, pale sand
        base = mix(base, pow(vec3(0.96, 0.94, 0.89), vec3(2.2)), 0.5);
    } else if (code == 10) {    // grass: two scales of noise
        base *= 0.9 + 0.12 * noise(p.xz / 0.7) + 0.06 * noise(p.xz / 0.08);
    } else if (code == 11) {    // clay tiles: rolls along the slope
        float roll = 0.5 + 0.5 * cos(across / 0.21 * 6.2831853);
        float row  = fract(down / 0.32);
        float tint = 0.93 + 0.12 * hash(vec2(floor(across / 0.21), floor(down / 0.32)));
        base *= tint * (0.78 + 0.24 * roll) * (0.82 + 0.18 * row);
    } else if (code == 12) {    // steel: brushed
        base *= 0.96 + 0.05 * noise(vec2(uv.x * 2.0, uv.y * 60.0));
    } else if (code == 14) {    // cladding: trapezoidal ribs every 25 cm
        float r = fract((top ? across : uv.x) / 0.25);
        base *= r < 0.18 ? 1.08 : (r < 0.24 || (r > 0.42 && r < 0.48) ? 0.8 : 0.97);
    } else if (code == 15) {    // insulation: fibres
        base *= 0.94 + 0.1 * noise(uv / 0.03);
    }

    vec3 normal = normalize(cross(dFdx(fragWorld), dFdy(fragWorld)));
    vec3 toEye  = normalize(fragEye - fragWorld);
    if (dot(normal, toEye) < 0.0) {
        normal = -normal;
    }

    if (code == 0) {
        // The bricks: glossy plastic, unchanged.
        vec3 sun      = normalize(vec3(-0.35, 0.85, 0.55));
        float diffuse = max(dot(normal, sun), 0.0);
        float up      = 0.5 + 0.5 * normal.y;
        vec3 ambient  = mix(vec3(0.20, 0.16, 0.14), vec3(0.42, 0.50, 0.66), up);
        vec3 sunColour = vec3(1.0, 0.94, 0.82);
        vec3 halfway   = normalize(sun + toEye);
        float specular = pow(max(dot(normal, halfway), 0.0), 90.0) * 0.3;
        float rim      = pow(1.0 - max(dot(normal, toEye), 0.0), 4.0) * 0.12;
        vec3 colour = base * (ambient + diffuse * sunColour * 1.05)
            + specular * sunColour + rim;
        colour += fragFlags.y * 0.08;
        outColor = vec4(colour, 1.0);
        return;
    }

    // Building materials: matt, a warm sun from the south-west at 35
    // degrees, a soft sky. The sun direction is in world space, which the
    // view turns with the building: a fixed light for a turning model.
    vec3 sun      = normalize(vec3(-0.55, 0.62, 0.55));
    float diffuse = max(dot(normal, sun), 0.0);
    float up      = 0.5 + 0.5 * normal.y;
    vec3 ambient  = mix(vec3(0.40, 0.38, 0.36), vec3(0.62, 0.66, 0.68), up);
    vec3 sunColour = vec3(1.0, 0.95, 0.86);
    vec3 colour   = base * (ambient + diffuse * sunColour * 0.75);
    if (code == 7 || code == 12 || code == 13) {
        vec3 halfway = normalize(sun + toEye);
        colour += pow(max(dot(normal, halfway), 0.0), 60.0) * 0.25 * sunColour;
    }
    colour += fragFlags.y * 0.08;
    outColor = vec4(colour, 1.0);
}
