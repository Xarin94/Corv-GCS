#version 440
// Terrain chunk (port of the vertex part of TerrainRenderer.js).
// Heights live in a texture array, one layer per chunk (R16 unorm with a
// +32768 offset: QRhi has no signed 16-bit format). A whole chunk uses one
// vertex buffer of (column, row) shared by every chunk of its grid size, the
// decimation being the index buffer. A chunk near the camera is drawn as
// patches of 8 x 8 samples instead, each at its own level: where a sample
// spans many pixels a patch has 2 or 4 vertices a sample, their height a
// Catmull-Rom bicubic through the samples (it passes through every measured
// height, so no summit is cut down). Every piece hangs a skirt under its
// border, which hides the cracks between neighbours drawn at other levels.
// The slope for the hillshade is taken per pixel (terrain.frag).
// A chunk with satellite imagery carries its layer in the image array; the
// image covers the chunk edge to edge, so (column, row) / (grid - 1) is its UV.

layout(location = 0) in vec3 grid;        // column, row (in the patch, fractions when subdivided), 1 on a skirt
layout(location = 1) in vec4 chunk;       // per instance: x0, z0, dx, dz
layout(location = 2) in vec2 layerMax;    // per instance: texture array layer, grid max index
layout(location = 3) in vec2 satSkirt;    // per instance: satellite image layer (-1 none), skirt depth (m)
layout(location = 4) in vec2 origin;      // per instance: first column, row of the patch (0, 0: a whole chunk)

layout(location = 0) out float vLight;
layout(location = 1) out float vH;
layout(location = 2) out vec2 vXZ;
layout(location = 3) out vec2 vGrid;
layout(location = 4) out float vDist;
layout(location = 5) out float vWater;
layout(location = 6) out vec3 vTint;
layout(location = 7) out vec2 vUV;
layout(location = 8) flat out float vSat;
layout(location = 9) flat out vec4 vChunk;   // heights layer, grid max index, dx, dz

layout(std140, binding = 0) uniform Buf {
    mat4 viewProj;
    vec4 camPos;      // xyz camera, w fog density
    vec4 params;      // x isolines only, y brightness, z schematic radius, w schematic (1) / height tint (0)
    vec4 extra;       // x triangle grid strength, yz triangle grid centre, w light theme
    vec4 zone;        // UAS zones window: world x, z of its north-west corner; 1 / width, 1 / height
    vec4 zone2;       // x zones on, y SAR survey on
    vec4 detailMap[4];   // satellite detail (fragment stage)
    vec4 detailWin[4];
    vec4 detailOn;
    vec4 sar;         // as zone, of the SAR survey
};
layout(binding = 1) uniform sampler2DArray heights;

int gmax;
int layer;

float hAt(ivec2 g)
{
    g = clamp(g, ivec2(0), ivec2(gmax));
    return floor(texelFetch(heights, ivec3(g, layer), 0).r * 65535.0 + 0.5) - 32768.0;
}

// The height the isolines follow, lightly smoothed: metre-level noise on flat
// ground would otherwise break a level into dozens of rings
float smoothAt(ivec2 g)
{
    return 0.5 * hAt(g) + 0.125 * (hAt(g + ivec2(1, 0)) + hAt(g - ivec2(1, 0)) + hAt(g + ivec2(0, 1)) + hAt(g - ivec2(0, 1)));
}

vec4 catmullRom(float t)
{
    float t2 = t * t, t3 = t2 * t;
    return vec4(-0.5 * t3 + t2 - 0.5 * t, 1.5 * t3 - 2.5 * t2 + 1.0, -1.5 * t3 + 2.0 * t2 + 0.5 * t, 0.5 * t3 - 0.5 * t2);
}

float bicubic(ivec2 g, vec2 f)
{
    vec4 wx = catmullRom(f.x), wy = catmullRom(f.y);
    float h = 0.0;
    for (int j = 0; j < 4; ++j) {
        float row = wx.x * hAt(g + ivec2(-1, j - 1)) + wx.y * hAt(g + ivec2(0, j - 1))
                  + wx.z * hAt(g + ivec2(1, j - 1)) + wx.w * hAt(g + ivec2(2, j - 1));
        h += wy[j] * row;
    }
    return h;
}

void main()
{
    gmax = int(layerMax.y + 0.5);
    layer = int(layerMax.x + 0.5);
    vec2 gp = origin + grid.xy;
    ivec2 g = ivec2(floor(gp + 1e-3));
    vec2 f = max(gp - vec2(g), vec2(0.0));
    float h, hs;
    if (f.x > 1e-3 || f.y > 1e-3) {
        // Between samples (a subdivided patch)
        h = bicubic(g, f);
        hs = mix(mix(smoothAt(g), smoothAt(g + ivec2(1, 0)), f.x), mix(smoothAt(g + ivec2(0, 1)), smoothAt(g + ivec2(1, 1)), f.x), f.y);
    } else {
        h = hAt(g);
        hs = smoothAt(g);
    }
    vH = hs;

    // Water: SRTM and GLO-30 flatten lakes to one height and the sea to 0 (the nearest sample)
    ivec2 gw = clamp(ivec2(floor(gp + 0.5)), ivec2(0), ivec2(gmax));
    float hw = hAt(gw);
    float water = 0.0;
    if (params.w > 0.5 && hw >= 0.0 && hAt(gw + ivec2(1, 0)) == hw && hAt(gw - ivec2(1, 0)) == hw
        && hAt(gw + ivec2(0, 1)) == hw && hAt(gw - ivec2(0, 1)) == hw) {
        bool isFlat = hAt(gw + ivec2(1, -1)) == hw && hAt(gw + ivec2(-1, -1)) == hw
                 && hAt(gw + ivec2(1, 1)) == hw && hAt(gw + ivec2(-1, 1)) == hw
                 && hAt(gw + ivec2(2, 0)) == hw && hAt(gw - ivec2(2, 0)) == hw
                 && hAt(gw + ivec2(0, 2)) == hw && hAt(gw - ivec2(0, 2)) == hw;
        water = isFlat ? 1.0 : 0.0;
    }
    vWater = water;

    vec3 world = vec3(chunk.x + gp.x * chunk.z, h - grid.z * satSkirt.y, chunk.y + gp.y * chunk.w);
    vXZ = world.xz;
    vGrid = gp;
    vChunk = vec4(float(layer), float(gmax), chunk.z, chunk.w);
    vLight = params.y;   // flat light at MAP BRIGHTNESS
    vDist = length(world - camPos.xyz);

    // Height palette of getHeightColor()
    const vec3 G = vec3(0.0431372549, 0.4, 0.137254902);
    const vec3 Y = vec3(0.902, 0.7647058824, 0.3529411765);
    const vec3 O = vec3(0.902, 0.494, 0.133);
    const vec3 R = vec3(0.906, 0.298, 0.235);
    const vec3 P = vec3(0.608, 0.349, 0.713);
    const vec3 B = vec3(0.204, 0.596, 0.858);
    vec3 tint = B;
    if (h <= -100.0) tint = vec3(0.0);
    else if (h <= 700.0) tint = G;
    else if (h <= 1400.0) tint = mix(G, Y, (h - 700.0) / 700.0);
    else if (h <= 2100.0) tint = mix(Y, O, (h - 1400.0) / 700.0);
    else if (h <= 2800.0) tint = mix(O, R, (h - 2100.0) / 700.0);
    else if (h <= 3500.0) tint = mix(R, P, (h - 2800.0) / 700.0);
    else if (h <= 4000.0) tint = mix(P, B, (h - 3500.0) / 500.0);
    vTint = tint;
    vUV = gp / float(gmax);
    vSat = satSkirt.x;

    gl_Position = viewProj * vec4(world, 1.0);
}
