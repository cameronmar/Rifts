#ifndef ANDROIDGLINVESTIGATIONS_MODEL_H
#define ANDROIDGLINVESTIGATIONS_MODEL_H

#include <vector>
#include "TextureAsset.h"

union Vector3 {
    struct {
        float x, y, z;
    };
    float idx[3];
};

union Vector2 {
    struct {
        float x, y;
    };
    struct {
        float u, v;
    };
    float idx[2];
};

union Vector4 {
    struct {
        float x, y, z, w;
    };
    struct {
        float r, g, b, a;
    };
    float idx[4];
};

struct Vertex {
    constexpr Vertex(const Vector3 &inPosition, const Vector2 &inUV, const Vector3 &inNormal = {0, 1, 0})
            : position(inPosition), uv(inUV), normal(inNormal) {}

    Vector3 position;
    Vector2 uv;
    Vector3 normal;
};

// 32-bit, not 16: large meshes (the old swamp terrain had ~75k vertices) go past
// uint16's 65535 ceiling - truncated indices wired those triangles to the
// wrong vertices (drawn as GL_UNSIGNED_INT in Shader::drawModel()).
typedef uint32_t Index;

class Model {
public:
    inline Model(
            std::vector<Vertex> vertices,
            std::vector<Index> indices,
            std::shared_ptr<TextureAsset> spTexture)
            : vertices_(std::move(vertices)),
              indices_(std::make_shared<const std::vector<Index>>(std::move(indices))),
              spTexture_(std::move(spTexture)) {}

    // Shares an existing index list instead of copying it - CPU-skinned
    // characters rebuild their Model every frame with the same triangles.
    inline Model(
            std::vector<Vertex> vertices,
            std::shared_ptr<const std::vector<Index>> sharedIndices,
            std::shared_ptr<TextureAsset> spTexture)
            : vertices_(std::move(vertices)),
              indices_(std::move(sharedIndices)),
              spTexture_(std::move(spTexture)) {}

    inline const Vertex *getVertexData() const {
        return vertices_.data();
    }

    inline size_t getVertexCount() const {
        return vertices_.size();
    }

    inline const size_t getIndexCount() const {
        return indices_->size();
    }

    inline const Index *getIndexData() const {
        return indices_->data();
    }

    inline const TextureAsset &getTexture() const {
        return *spTexture_;
    }

    inline const std::vector<Vertex> &vertices() const { return vertices_; }
    inline const std::shared_ptr<const std::vector<Index>> &sharedIndices() const { return indices_; }
    inline const std::shared_ptr<TextureAsset> &sharedTexture() const { return spTexture_; }

private:
    std::vector<Vertex> vertices_;
    std::shared_ptr<const std::vector<Index>> indices_;
    std::shared_ptr<TextureAsset> spTexture_;
};

#endif //ANDROIDGLINVESTIGATIONS_MODEL_H