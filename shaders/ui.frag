#version 330 core
in vec2 vUV;
in vec4 vColor;
out vec4 FragColor;

uniform sampler2D uFont;

void main()
{
    // 字形与纯色块共用一条管线：字形区域取自图集，纯色块取白色像素
    float a = texture(uFont, vUV).r;
    FragColor = vec4(vColor.rgb, vColor.a * a);
}
