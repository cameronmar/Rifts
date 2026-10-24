#ifndef RIFTS_GLBLOADER_H
#define RIFTS_GLBLOADER_H

#include <memory>
#include <string>
#include <android/asset_manager.h>
#include "Model.h"

// Loads a single-mesh GLB asset (as exported by the project's optimize pipeline:
// simplified geometry, one primitive, one baseColor texture) into this engine's
// unlit Model/Vertex format. Real 3D models replacing the procedural sprite
// billboards - see Renderer::createModels().
class GLBLoader {
public:
    // fallbackR/G/B are used when the asset has no baseColor texture (e.g. the
    // untextured orc scan) - the mesh renders as a flat-shaded solid instead.
    // normalize = false keeps the file's own coordinates (for weapons and
    // other attachments authored in a joint's local space).
    static std::shared_ptr<Model> load(AAssetManager *assetManager, const std::string &assetPath,
                                        uint8_t fallbackR = 200, uint8_t fallbackG = 200, uint8_t fallbackB = 200,
                                        bool normalize = true);
};

#endif //RIFTS_GLBLOADER_H
