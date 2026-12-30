#pragma once

#include <cstdint>
#include <vector>

struct MeshVertex {
    float pos[3];
    float normal[3];
    float color[3];
};

struct MeshData {
    std::vector<MeshVertex> vertices;
    std::vector<uint32_t>   indices;
};

// Procedural 3D speedboat (local space: +X = bow/forward, +Y = up, +Z = starboard)
MeshData buildBoatMesh();

// Procedural 3D floating navigation buoy
MeshData buildBuoyMesh();

// Procedural 3D floating billboard barge (in-world ad placement)
MeshData buildBargeMesh();
