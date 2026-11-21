#pragma once

#include "Gpu/Rendering/PushConstants.h"
#include <Math/Math.h>

namespace Gui::Controler {

class TransformController
{
    using PushConstants = ::Gpu::Rendering::PushConstants;

    public:

        TransformController();

        void setPosition(glm::vec3 position);
        void setDirection(glm::vec3 direction);
        void setUp(glm::vec3 up);
        //--------------------------------------------------------------------------------------------------------------

        void setPerspective(float fovy, float aspect, float near, float far, bool isVulkan = true);
        //--------------------------------------------------------------------------------------------------------------

        void rotX(float dPhi);
        void rotY(float dPhi);
        void rotZ(float dPhi);
        void zoom(float dz);
        //--------------------------------------------------------------------------------------------------------------

        const Math::mat4& viewMatrix() const;
        const Math::mat4& projectionMatrix() const;
        const Math::mat4& rotMatrix() const;
        const Math::mat4& pvmMatrix() const;
        //const PushConstants* pushConstants() const {return &mPushConstants;}
        //--------------------------------------------------------------------------------------------------------------

    private:

        void updateView();
        void update();
        //--------------------------------------------------------------------------------------------------------------

        float     mZoom;
        Math::vec3 mPosition;
        Math::vec3 mDirection;
        Math::vec3 mUp;
        //--------------------------------------------------------------------------------------------------------------

        Math::mat4 mView;
        Math::mat4 mProjection;

        //PushConstants mPushConstants;
        Math::mat4 mRotate;
        Math::mat4 mTransform;
        //--------------------------------------------------------------------------------------------------------------
};
//----------------------------------------------------------------------------------------------------------------------

}// namespace ----------------------------------------------------------------------------------------------------------