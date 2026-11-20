#pragma once

#include <memory>

namespace Gpu 
{

namespace Pipeline
{
    class RenderPipeline;
}

namespace Meshes 
{
    class Mesh;
}

class Texture;


class RenderObject
{
    public:

        using MeshPtr     = std::unique_ptr<Meshes::Mesh>;
        using TexturePtr  = std::unique_ptr<Texture>;
        using PipelinePtr = std::unique_ptr<Pipeline::RenderPipeline>;
        //--------------------------------------------------------------------------------------------------------------


    //private:

        MeshPtr     mMesh{nullptr};
        TexturePtr  mTexture{nullptr};
        PipelinePtr mPipeline{nullptr};
        //--------------------------------------------------------------------------------------------------------------

};
//----------------------------------------------------------------------------------------------------------------------

} // namespace Gpu -----------------------------------------------------------------------------------------------------