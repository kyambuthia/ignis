#pragma once

#include <cstdint>
#include <vector>

struct MeshVertex {
    float pos[3];
    float normal[3];
    float color[3];
    float uv[2];
};

struct MeshData {
    std::vector<MeshVertex> vertices;
    std::vector<uint32_t>   indices;
};

// Procedural 3D speedboat (local space: +X = bow/forward, +Y = up, +Z = starboard)
MeshData buildBoatMesh();

// Procedural 3D floating navigation buoy
MeshData buildBuoyMesh();

// Procedural 3D F1-style floating billboard barge ("APEX MARINE")
MeshData buildBargeMesh();

// Procedural 3D F1-style overhead start/finish gantry arch ("IGNIS GP")
MeshData buildGantryMesh();
