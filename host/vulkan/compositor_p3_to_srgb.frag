#version 450
#extension GL_ARB_separate_shader_objects : enable

layout(binding = 0) uniform sampler2D texSampler;
layout(binding = 1) uniform UniformBufferObject {
    mat4 posTransform;
    mat4 texcoordTransform;
    mat4 colorTransform;
    uvec4 mode;
    vec4 alpha;
    vec4 color;
} ubo;

layout(location = 0) in vec2 fragTexCoord;

layout(location = 0) out vec4 outColor;

// Display-P3 (D65) -> sRGB (D65) linear gamut conversion matrix.
// Column-major per GLSL convention (mat3(col0, col1, col2)).
const mat3 kP3ToSrgb = mat3(
     1.2247472612, -0.0420587850, -0.0196421933,
     -0.2249046118, 1.0420813415, -0.0786549202,
     -0.0000018272,  0.0000005163, 1.0985373350
    );

vec3 p3ToSrgb(vec3 c) {
    return clamp(kP3ToSrgb * c, 0.0, 1.0);
}

void main() {
    if (ubo.mode.x == 2) {
        vec4 sampled = texture(texSampler, fragTexCoord);
        sampled.rgb = p3ToSrgb(sampled.rgb);
        outColor = ubo.alpha * sampled;
    } else if (ubo.mode.x == 3) {
        // Solid-color path is authored in the compositor's target color space,
        // do not convert it here.
        outColor = ubo.alpha * ubo.color;
    } else {
        outColor = vec4(0.0, 1.0, 0.0, 1.0);
    }
    outColor = ubo.colorTransform * outColor;
}
