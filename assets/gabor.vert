// EyeRIS vertex interface: preserve uniform names and packed attribute layout.
#version 430 core

// Uniforms definitions common to all vertex shaders
uniform mat4 sd_projectionMatrix;
uniform mat4 sd_modelMatrix;

// vertexLocation.xy = plane vertex position; .zw = normalized texture coordinates.
layout (location = 0) in vec4 vertexLocation;
out vec2 textureLocation;

void main(void)
{
    // Transform plane geometry; pass UVs unchanged so composite/background samples align.
    gl_Position = sd_projectionMatrix * sd_modelMatrix * vec4(vertexLocation.xy, 0.0, 1.0);
    textureLocation = vertexLocation.zw;
}
