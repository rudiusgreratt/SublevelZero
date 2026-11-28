#version 330 core
layout (location = 0) in vec2 aPos;   // NDC
layout (location = 1) in vec2 aUV;    // 字体图集坐标 (0..1)
layout (location = 2) in vec4 aColor;

out vec2 vUV;
out vec4 vColor;

void main()
{
    vUV = aUV;
    vColor = aColor;
    gl_Position = vec4(aPos, 0.0, 1.0);
}
