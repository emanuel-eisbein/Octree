#include "Math.h"

namespace Math { //-----------------------------------------------------------------------------------------------------

mat4 identity() {
    vec4 col0 = {1.0f, 0.0f, 0.0f, 0.0f};
    vec4 col1 = {0.0f, 1.0f, 0.0f, 0.0f};
    vec4 col2 = {0.0f, 0.0f, 1.0f, 0.0f};
    vec4 col3 = {0.0f, 0.0f, 0.0f, 1.0f};
    return mat4(col0, col1, col2, col3);
}
//----------------------------------------------------------------------------------------------------------------------

mat4 translation(const vec3& dPos) {
    vec4 col0 = {1.0f, 0.0f, 0.0f, 0.0f};
    vec4 col1 = {0.0f, 1.0f, 0.0f, 0.0f};
    vec4 col2 = {0.0f, 0.0f, 1.0f, 0.0f};
    vec4 col3 = {dPos[0], dPos[1], dPos[2], 1.0f};
    return mat4(col0, col1, col2, col3);
}
//----------------------------------------------------------------------------------------------------------------------

mat4 rotation(const vec3& axis, float theta) 
{
    float c = cosf(theta);
    float s = sinf(theta);
    
    vec4 col0 = 
    {
        float(axis[0] * axis[0] * (1.0 - c) + c),
        float(axis[0] * axis[1] * (1.0 - c) + axis[2] * s),
        float(axis[0] * axis[2] * (1.0 - c) - axis[1] * s),
        0.0f
    };

    vec4 col1 = 
    {
        float(axis[1] * axis[0] * (1.0 - c) - axis[2] * s),
        float(axis[1] * axis[1] * (1.0 - c) + c),
        float(axis[1] * axis[2] * (1.0 - c) + axis[0] * s),
        0.0f
    };

    vec4 col2 = 
    {
        float(axis[2] * axis[0] * (1.0 - c) + axis[1] * s),
        float(axis[2] * axis[1] * (1.0 - c) - axis[0] * s),
        float(axis[2] * axis[2] * (1.0 - c) + c),
        0.0f
    };

    vec4 col3 = {0.0f, 0.0f, 0.0f, 1.0f};

    return mat4(col0, col1, col2, col3);
}
//----------------------------------------------------------------------------------------------------------------------

mat2 rotation(float theta) 
{
    float c = cosf(theta);
    float s = sinf(theta);

    return mat2
    {
        {c, -s},
        {s, c}
    };
}
//----------------------------------------------------------------------------------------------------------------------

mat4 scale(float factor) 
{
    vec4 col0 = {factor,   0.0f,   0.0f, 0.0f};
    vec4 col1 = {  0.0f, factor,   0.0f, 0.0f};
    vec4 col2 = {  0.0f,   0.0f, factor, 0.0f};
    vec4 col3 = {  0.0f,   0.0f,   0.0f, 1.0f};
    return mat4(col0, col1, col2, col3);
}
//----------------------------------------------------------------------------------------------------------------------

mat4 perspectiveProjection(float fovy, float aspect, float near, float far) {

    float yScale = 1.0 / tanf(fovy * 0.5);
    float xScale = yScale / aspect;
    float zRange = near - far;
    float zScale = (far) / zRange;

    vec4 col0 = { xScale,   0.0f,    0.0f,  0.0f};
    vec4 col1 = {   0.0f, yScale,    0.0f,  0.0f};
    vec4 col2 = {   0.0f,   0.0f,  zScale, -1.0f};
    vec4 col3 = {   0.0f,   0.0f, near*zScale,  0.0f};

    return mat4(col0, col1, col2, col3);
}
//----------------------------------------------------------------------------------------------------------------------

mat4 cameraView(const vec3& right, const vec3& up, const vec3& forwards, const vec3& pos) {

    vec4 col0 = {right[0], up[0], -forwards[0], 0.0f};
    vec4 col1 = {right[1], up[1], -forwards[1], 0.0f};
    vec4 col2 = {right[2], up[2], -forwards[2], 0.0f};
    vec4 col3 = {-dot(right, pos), -dot(up, pos), dot(forwards, pos), 1.0f};
    
    return mat4(col0, col1, col2, col3);
}
//----------------------------------------------------------------------------------------------------------------------

} // namespace Math ----------------------------------------------------------------------------------------------------



