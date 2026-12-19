#version 460 core
layout (location = 0) in vec3 aPos;
layout (location = 1) in vec3 aNormal;
layout (location = 2) in vec2 aTexCoords;
layout (location = 3) in vec3 aColor;

out vec3 FragPos;
out vec3 Normal;
out vec2 TexCoords;
out vec3 VertexColor;

uniform mat4 model = mat4(1.0);
uniform mat4 view = mat4(1.0);
uniform mat4 projection = mat4(1.0);
uniform float outlineWidth = 0.0;

void main()
{
    FragPos = vec3(model * vec4(aPos, 1.0));
    Normal = mat3(transpose(inverse(model))) * aNormal;
    if (outlineWidth > 0.0)
    {
        vec3 n = (length(Normal) > 0.0001) ? normalize(Normal) : vec3(0.0);
        FragPos += n * outlineWidth;
    }
    TexCoords = aTexCoords;
    VertexColor = aColor;

    gl_Position = projection * view * vec4(FragPos, 1.0);
}
