#ifndef RIFTS_MODELLOADER_H
#define RIFTS_MODELLOADER_H

#include <string>
#include <vector>
#include <android/asset_manager.h>
#include "Model.h"

class ModelLoader {
public:
    static std::shared_ptr<Model> loadOBJ(AAssetManager* assetManager, const std::string& filename, std::shared_ptr<TextureAsset> texture);
};

#endif //RIFTS_MODELLOADER_H
