#pragma once

#include <glm/glm.hpp>

namespace Math { //-----------------------------------------------------------------------------------------------------

using vec2 = glm::vec2;
using vec3 = glm::vec3;
using vec4 = glm::vec4;
using mat2 = glm::mat2;
using mat3 = glm::mat3;
using mat4 = glm::mat4;
using glm::dot;
using glm::cross;
using glm::length;
using glm::normalize;
//----------------------------------------------------------------------------------------------------------------------

mat4 identity();
//------------------------------------------------------------------------------------------------------------------

/// @brief Builds a translation matrix that translates by the supplied vector
/// @param dPos the translation vector
/// @return the translation matrix
mat4 translation(const vec3& dPos);
//------------------------------------------------------------------------------------------------------------------

/// @brief Builds a rotation matrix that rotates about the supplied axis by an
/// @param theta (given in radians).
/// @param axis The axis should be normalized.
/// @return the rotation matrix
mat4 rotation(const vec3& axis, float theta);
//------------------------------------------------------------------------------------------------------------------

/// @brief Builds a rotation matrix that rotates about the z axis by an
/// @param theta (given in radians).
/// @return the rotation matrix
mat2 rotation(float theta);
//------------------------------------------------------------------------------------------------------------------

/// @brief Builds a scale matrix that uniformly scales all axes by the supplied factor
/// @param factor the sthe scale matrix
mat4 scale(float factor);
//------------------------------------------------------------------------------------------------------------------

/// @brief Builds a symmetric perspective projection matrix with the supplied aspect ratio,
/// @param fovy vertical field of view (in radians)
/// @param aspect aspect ratio
/// @param near the near clib distance
/// @param fare the fare clib distance
/// @return the projection matrix
mat4 perspectiveProjection(float fovy, float aspect, float near, float far);
//------------------------------------------------------------------------------------------------------------------

mat4 cameraView(const vec3& right, const vec3& up, const vec3& forwards, const vec3& pos);
//------------------------------------------------------------------------------------------------------------------

} // namespace Math ----------------------------------------------------------------------------------------------------
