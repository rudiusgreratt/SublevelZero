#version 330 core
// 全屏三角：无需 VBO，用 gl_VertexID 生成
out vec2 vUV;

void main()
{
    vec2 p = vec2(float((gl_VertexID & 1) * 4 - 1), float((gl_VertexID >> 1) * 4 - 1));
    gl_Position = vec4(p, 0.0, 1.0);
    vUV = p * 0.5 + 0.5;
}
