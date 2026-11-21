//
//  mtlm.h
//  HelloMetalCpp2
//
//  Created by Emu on 01.04.26.
//

#pragma once
#include <glm/fwd.hpp>

namespace mtlm {

    /// @brief the identity matrix
    /// @return the identity matrix
    glm::mat4 identity();
    //------------------------------------------------------------------------------------------------------------------

    /// @brief Builds a translation matrix that translates by the supplied vector
    /// @param dPos the translation vector
    /// @return the translation matrix
    glm::mat4 translation(glm::vec3 dPos);
    //------------------------------------------------------------------------------------------------------------------

    /// @brief Builds a rotation matrix that rotates about the supplied axis by an
    /// @param theta (given in radians).
    /// @param axis The axis should be normalized.
    /// @return the rotation matrix
    glm::mat4 rotation(glm::vec3 axis, float theta);
    //------------------------------------------------------------------------------------------------------------------

    /// @brief Builds a scale matrix that uniformly scales all axes by the supplied factor
    /// @param factor the sthe scale matrix
    glm::mat4 scale(float factor);
    //------------------------------------------------------------------------------------------------------------------

    /// @brief Builds a symmetric perspective projection matrix with the supplied aspect ratio,
    /// @param fovy vertical field of view (in radians)
    /// @param aspect aspect ratio
    /// @param near the near clib distance
    /// @param fare the fare clib distance
    /// @return the projection matrix
    glm::mat4 perspective_projection(float fovy, float aspect, float near, float far);
    //------------------------------------------------------------------------------------------------------------------
    
    glm::mat4 camera_view(glm::vec3 right, glm::vec3 up, glm::vec3 forwards, glm::vec3 pos);
    //------------------------------------------------------------------------------------------------------------------
}
//----------------------------------------------------------------------------------------------------------------------
