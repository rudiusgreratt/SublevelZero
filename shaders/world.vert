#version 330 core
// ------------------------------------------------------------------
// Sublevel Zero - world vertex stage
// Input attributes are baked by the C++ side (World::buildMesh).
// ------------------------------------------------------------------
layout (location = 0) in vec3  aPos;
layout (location = 1) in vec3  aNormal;
layout (location = 2) in vec2  aUV;
layout (location = 3) in float aMat;   // 0 carpet 1 ceiling 2 wallpaper 3 lamp 4 wood 5 dark
layout (location = 4) in float aAux;   // per surface variation / lamp strength

uniform mat4 uViewProj;

out vec3  vPos;
out vec3  vNrm;
out vec2  vUV;
out float vMat;
out float vAux;

void main()
{
    vPos  = aPos;
    vNrm  = aNormal;
    vUV   = aUV;
    vMat  = aMat;
    vAux  = aAux;
    gl_Position = uViewProj * vec4(aPos, 1.0);
}
