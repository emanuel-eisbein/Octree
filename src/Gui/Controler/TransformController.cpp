#include "TransformController.h"
#include "Math/Math.h"

using namespace Gui::Controler;
using namespace ::Math;

TransformController::TransformController()
    : mZoom{4.0f},
      mPosition{0.0f, 0.0f, mZoom},
      mDirection{0.0f, 0.0f, -1.0f},
      mUp{0.0f, 1.0f, 0.0f},
      mView(::Math::identity()),
      mProjection(::Math::identity()),
      mTransform(identity()),
      mRotate(identity())
{
    updateView();
    update();
}
//----------------------------------------------------------------------------------------------------------------------

void TransformController::setPosition(vec3 position)
{
    mPosition = position;
    updateView();
    update();
}
//----------------------------------------------------------------------------------------------------------------------

void TransformController::setDirection(vec3 direction)
{
    mDirection = normalize(direction);
    updateView();
    update();
}
//----------------------------------------------------------------------------------------------------------------------

void TransformController::setUp(Math::vec3 up)
{
    mUp = Math::normalize(up);
    updateView();
    update();
}
//----------------------------------------------------------------------------------------------------------------------

void TransformController::setPerspective(float fovy, float aspect, float near, float far, bool isVulkan)
{
    mProjection = perspectiveProjection(fovy, aspect, near, far);

    // Vulkan zaehlt im NDC nach unten, OpenGL/Metal nach oben. Ohne diese
    // Spiegelung steht das Bild auf dem Kopf. Sie gehoert hierher und nicht in
    // mtlm, weil mtlm reine Mathematik bleiben soll.
    if(isVulkan) mProjection[1][1] *= -1.0f;

    update();
}
//----------------------------------------------------------------------------------------------------------------------

void TransformController::updateView()
{
    auto right = Math::normalize(Math::cross(mDirection, mUp));
    auto up = Math::cross(right, mDirection);

    mView = cameraView(right, up, mDirection, mPosition);
}
//----------------------------------------------------------------------------------------------------------------------

void TransformController::update()
{
    //mPushConstants.pvm = mProjection * mView * mPushConstants.rot;
    mTransform = mProjection * mView * mRotate;
}
//----------------------------------------------------------------------------------------------------------------------

const glm::mat4& TransformController::viewMatrix() const
{
    return mView;
}
//----------------------------------------------------------------------------------------------------------------------

const glm::mat4& TransformController::projectionMatrix() const
{
    return mProjection;
}
//----------------------------------------------------------------------------------------------------------------------

const glm::mat4& TransformController::pvmMatrix() const
{
    return mTransform;
}
//----------------------------------------------------------------------------------------------------------------------

const glm::mat4& TransformController::rotMatrix() const
{
    return mRotate;
}
//----------------------------------------------------------------------------------------------------------------------

void TransformController::rotX(float dPhi)
{
    mRotate = rotation(vec3{1, 0, 0}, dPhi) * mRotate;
    update();
}
//----------------------------------------------------------------------------------------------------------------------

void TransformController::rotY(float dPhi)
{
    mRotate = rotation(vec3{0, 1, 0}, dPhi) * mRotate;
    update();
}
//----------------------------------------------------------------------------------------------------------------------

void TransformController::rotZ(float dPhi)
{
    mRotate = rotation(vec3{0, 0, 1}, dPhi) * mRotate;
    update();
}
//----------------------------------------------------------------------------------------------------------------------

void TransformController::zoom(float dz)
{
    mZoom += dz;
    setPosition(vec3{0.f, 0.f, mZoom});
    update();
}
//----------------------------------------------------------------------------------------------------------------------
