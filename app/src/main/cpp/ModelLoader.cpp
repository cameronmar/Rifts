#include "ModelLoader.h"
#include <sstream>
#include <vector>
#include "AndroidOut.h"

std::shared_ptr<Model> ModelLoader::loadOBJ(AAssetManager* assetManager, const std::string& filename, std::shared_ptr<TextureAsset> texture) {
    AAsset* asset = AAssetManager_open(assetManager, filename.c_str(), AASSET_MODE_BUFFER);
    if (!asset) {
        aout << "Failed to open OBJ file: " << filename << std::endl;
        return nullptr;
    }

    off_t length = AAsset_getLength(asset);
    std::vector<char> buffer(length);
    AAsset_read(asset, buffer.data(), length);
    AAsset_close(asset);

    std::string content(buffer.begin(), buffer.end());
    std::istringstream stream(content);
    std::string line;

    std::vector<Vector3> temp_positions;
    std::vector<Vector2> temp_uvs;
    std::vector<Vertex> final_vertices;
    std::vector<Index> final_indices;

    while (std::getline(stream, line)) {
        std::istringstream line_stream(line);
        std::string prefix;
        line_stream >> prefix;

        if (prefix == "v") {
            Vector3 pos;
            line_stream >> pos.x >> pos.y >> pos.z;
            temp_positions.push_back(pos);
        } else if (prefix == "vt") {
            Vector2 uv;
            line_stream >> uv.u >> uv.v;
            temp_uvs.push_back(uv);
        } else if (prefix == "f") {
            std::string v1, v2, v3;
            line_stream >> v1 >> v2 >> v3;

            auto parseFace = [&](const std::string& v) {
                std::istringstream v_stream(v);
                std::string part;
                int p_idx = -1, t_idx = -1;

                if (std::getline(v_stream, part, '/')) p_idx = std::stoi(part) - 1;
                if (std::getline(v_stream, part, '/')) if (!part.empty()) t_idx = std::stoi(part) - 1;

                Vector3 pos = (p_idx >= 0) ? temp_positions[p_idx] : Vector3{0,0,0};
                Vector2 uv = (t_idx >= 0) ? temp_uvs[t_idx] : Vector2{0,0};

                final_vertices.push_back(Vertex(pos, uv));
                final_indices.push_back((Index)(final_vertices.size() - 1));
            };

            parseFace(v1); parseFace(v2); parseFace(v3);
        }
    }

    aout << "Loaded OBJ: " << filename << " with " << final_vertices.size() << " vertices." << std::endl;
    return std::make_shared<Model>(final_vertices, final_indices, texture);
}
