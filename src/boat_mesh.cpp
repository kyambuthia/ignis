#include "boat_mesh.hpp"
#include "math3d.hpp"

#include <cmath>

namespace {

void addQuad(MeshData& m,
             const Vec3& a, const Vec3& b, const Vec3& c, const Vec3& d,
             const Vec3& col)
{
    Vec3 n = normalize(cross(b - a, c - a));
    uint32_t base = static_cast<uint32_t>(m.vertices.size());
    m.vertices.push_back({{a.x, a.y, a.z}, {n.x, n.y, n.z}, {col.x, col.y, col.z}, {-1.0f, -1.0f}});
    m.vertices.push_back({{b.x, b.y, b.z}, {n.x, n.y, n.z}, {col.x, col.y, col.z}, {-1.0f, -1.0f}});
    m.vertices.push_back({{c.x, c.y, c.z}, {n.x, n.y, n.z}, {col.x, col.y, col.z}, {-1.0f, -1.0f}});
    m.vertices.push_back({{d.x, d.y, d.z}, {n.x, n.y, n.z}, {col.x, col.y, col.z}, {-1.0f, -1.0f}});
    m.indices.push_back(base + 0);
    m.indices.push_back(base + 1);
    m.indices.push_back(base + 2);
    m.indices.push_back(base + 0);
    m.indices.push_back(base + 2);
    m.indices.push_back(base + 3);
}


void addTexturedQuad(MeshData& m,
                     const Vec3& a, const Vec3& b, const Vec3& c, const Vec3& d,
                     float u0, float v0, float u1, float v1)
{
    Vec3 n = normalize(cross(b - a, c - a));
    uint32_t base = static_cast<uint32_t>(m.vertices.size());
    m.vertices.push_back({{a.x, a.y, a.z}, {n.x, n.y, n.z}, {1.0f, 1.0f, 1.0f}, {u0, v1}});
    m.vertices.push_back({{b.x, b.y, b.z}, {n.x, n.y, n.z}, {1.0f, 1.0f, 1.0f}, {u1, v1}});
    m.vertices.push_back({{c.x, c.y, c.z}, {n.x, n.y, n.z}, {1.0f, 1.0f, 1.0f}, {u1, v0}});
    m.vertices.push_back({{d.x, d.y, d.z}, {n.x, n.y, n.z}, {1.0f, 1.0f, 1.0f}, {u0, v0}});
    m.indices.push_back(base + 0);
    m.indices.push_back(base + 1);
    m.indices.push_back(base + 2);
    m.indices.push_back(base + 0);
    m.indices.push_back(base + 2);
    m.indices.push_back(base + 3);
}

void addTri(MeshData& m,
            const Vec3& a, const Vec3& b, const Vec3& c,
            const Vec3& col)
{
    Vec3 n = normalize(cross(b - a, c - a));
    uint32_t base = static_cast<uint32_t>(m.vertices.size());
    m.vertices.push_back({{a.x, a.y, a.z}, {n.x, n.y, n.z}, {col.x, col.y, col.z}, {-1.0f, -1.0f}});
    m.vertices.push_back({{b.x, b.y, b.z}, {n.x, n.y, n.z}, {col.x, col.y, col.z}, {-1.0f, -1.0f}});
    m.vertices.push_back({{c.x, c.y, c.z}, {n.x, n.y, n.z}, {col.x, col.y, col.z}, {-1.0f, -1.0f}});
    m.indices.push_back(base + 0);
    m.indices.push_back(base + 1);
    m.indices.push_back(base + 2);
}

void addBox(MeshData& m, const Vec3& center, const Vec3& half, const Vec3& col)
{
    Vec3 p000{center.x - half.x, center.y - half.y, center.z - half.z};
    Vec3 p100{center.x + half.x, center.y - half.y, center.z - half.z};
    Vec3 p110{center.x + half.x, center.y + half.y, center.z - half.z};
    Vec3 p010{center.x - half.x, center.y + half.y, center.z - half.z};
    Vec3 p001{center.x - half.x, center.y - half.y, center.z + half.z};
    Vec3 p101{center.x + half.x, center.y - half.y, center.z + half.z};
    Vec3 p111{center.x + half.x, center.y + half.y, center.z + half.z};
    Vec3 p011{center.x - half.x, center.y + half.y, center.z + half.z};

    addQuad(m, p010, p110, p111, p011, col);
    addQuad(m, p001, p101, p100, p000, col);
    addQuad(m, p100, p101, p111, p110, col);
    addQuad(m, p001, p000, p010, p011, col);
    addQuad(m, p001, p011, p111, p101, col);
    addQuad(m, p000, p100, p110, p010, col);
}

} // namespace

MeshData buildBoatMesh()
{
    MeshData m;

    const Vec3 hullWhite {0.92f, 0.93f, 0.95f};
    const Vec3 hullStripe{0.94f, 0.38f, 0.12f};
    const Vec3 hullBottom{0.16f, 0.22f, 0.30f};
    const Vec3 teakDeck  {0.68f, 0.48f, 0.28f};
    const Vec3 cabinCol  {0.96f, 0.96f, 0.98f};
    const Vec3 glassCol  {0.14f, 0.28f, 0.42f};
    const Vec3 motorCol  {0.18f, 0.20f, 0.23f};
    const Vec3 lightCol  {1.00f, 0.88f, 0.35f};

    struct Section {
        float x;
        float halfW;
        float keelY;
        float chineY;
        float deckY;
    };
    const Section secs[] = {
        {-1.00f, 0.42f, -0.22f, -0.04f, 0.20f},
        {-0.45f, 0.46f, -0.24f, -0.04f, 0.22f},
        { 0.15f, 0.44f, -0.22f, -0.02f, 0.24f},
        { 0.68f, 0.30f, -0.16f,  0.04f, 0.28f},
        { 1.10f, 0.11f, -0.06f,  0.12f, 0.33f},
    };

    const int nSec = static_cast<int>(sizeof(secs) / sizeof(secs[0]));
    for (int i = 0; i + 1 < nSec; ++i) {
        const auto& s0 = secs[i];
        const auto& s1 = secs[i + 1];

        Vec3 k0{s0.x, s0.keelY, 0.0f},  k1{s1.x, s1.keelY, 0.0f};
        Vec3 cs0{s0.x, s0.chineY,  s0.halfW * 0.90f}, cs1{s1.x, s1.chineY,  s1.halfW * 0.90f};
        Vec3 cp0{s0.x, s0.chineY, -s0.halfW * 0.90f}, cp1{s1.x, s1.chineY, -s1.halfW * 0.90f};
        Vec3 ds0{s0.x, s0.deckY,   s0.halfW},         ds1{s1.x, s1.deckY,   s1.halfW};
        Vec3 dp0{s0.x, s0.deckY,  -s0.halfW},         dp1{s1.x, s1.deckY,  -s1.halfW};

        addQuad(m, k0, k1, cs1, cs0, hullBottom);
        addQuad(m, cp0, cp1, k1, k0, hullBottom);

        Vec3 sideCol = (i >= 2) ? hullStripe : hullWhite;
        addQuad(m, cs0, cs1, ds1, ds0, sideCol);
        addQuad(m, dp0, dp1, cp1, cp0, sideCol);
    }

    for (int i = 0; i + 1 < nSec; ++i) {
        const auto& s0 = secs[i];
        const auto& s1 = secs[i + 1];
        Vec3 ds0{s0.x, s0.deckY,  s0.halfW}, ds1{s1.x, s1.deckY,  s1.halfW};
        Vec3 dp0{s0.x, s0.deckY, -s0.halfW}, dp1{s1.x, s1.deckY, -s1.halfW};
        addQuad(m, dp0, ds0, ds1, dp1, teakDeck);
    }

    const auto& sb = secs[nSec - 1];
    Vec3 tip{1.32f, 0.36f, 0.0f};
    Vec3 kb{sb.x, sb.keelY, 0.0f};
    Vec3 csb{sb.x, sb.chineY, sb.halfW * 0.90f};
    Vec3 cpb{sb.x, sb.chineY, -sb.halfW * 0.90f};
    Vec3 dsb{sb.x, sb.deckY, sb.halfW};
    Vec3 dpb{sb.x, sb.deckY, -sb.halfW};
    addTri(m, kb, tip, csb, hullBottom);
    addTri(m, cpb, tip, kb, hullBottom);
    addTri(m, csb, tip, dsb, hullStripe);
    addTri(m, dpb, tip, cpb, hullStripe);
    addTri(m, dpb, dsb, tip, teakDeck);

    const auto& st = secs[0];
    addQuad(m,
            {st.x, st.keelY, 0.0f},
            {st.x, st.chineY, st.halfW * 0.90f},
            {st.x, st.deckY, st.halfW},
            {st.x, st.deckY, -st.halfW},
            hullWhite);
    addTri(m,
           {st.x, st.keelY, 0.0f},
           {st.x, st.deckY, -st.halfW},
           {st.x, st.chineY, -st.halfW * 0.90f},
           hullWhite);

    // Cabin / Pilothouse
    addBox(m, {-0.12f, 0.36f, 0.0f}, {0.34f, 0.14f, 0.28f}, cabinCol);
    addQuad(m,
            {0.22f, 0.48f, -0.25f},
            {0.34f, 0.25f, -0.25f},
            {0.34f, 0.25f,  0.25f},
            {0.22f, 0.48f,  0.25f},
            glassCol);
    addQuad(m, {-0.38f, 0.32f, 0.285f}, {0.16f, 0.32f, 0.285f}, {0.16f, 0.44f, 0.285f}, {-0.38f, 0.44f, 0.285f}, glassCol);
    addQuad(m, {0.16f, 0.32f, -0.285f}, {-0.38f, 0.32f, -0.285f}, {-0.38f, 0.44f, -0.285f}, {0.16f, 0.44f, -0.285f}, glassCol);

    // Cabin roof, mast, and navigation light
    addBox(m, {-0.14f, 0.52f, 0.0f}, {0.38f, 0.03f, 0.31f}, hullStripe);
    addBox(m, {-0.28f, 0.68f, 0.0f}, {0.025f, 0.15f, 0.025f}, motorCol);
    addBox(m, {-0.28f, 0.85f, 0.0f}, {0.045f, 0.045f, 0.045f}, lightCol);

    // Outboard motor at stern
    addBox(m, {-1.10f, 0.18f, 0.0f}, {0.12f, 0.16f, 0.11f}, motorCol);
    addBox(m, {-1.12f, -0.06f, 0.0f}, {0.06f, 0.14f, 0.04f}, motorCol);

    return m;
}

MeshData buildBuoyMesh()
{
    MeshData m;
    const Vec3 floatOrange{0.98f, 0.42f, 0.10f};
    const Vec3 towerYellow{1.00f, 0.82f, 0.22f};
    const Vec3 beaconWhite{1.00f, 0.96f, 0.72f};

    constexpr int N = 10;
    constexpr float kPi = 3.14159265f;
    float rOut = 0.65f;
    float yBot = -0.15f, yTop = 0.22f;
    for (int i = 0; i < N; ++i) {
        float a0 = (2.0f * kPi * i) / N;
        float a1 = (2.0f * kPi * (i + 1)) / N;
        Vec3 b0{rOut * std::cos(a0), yBot, rOut * std::sin(a0)};
        Vec3 b1{rOut * std::cos(a1), yBot, rOut * std::sin(a1)};
        Vec3 t0{rOut * std::cos(a0), yTop, rOut * std::sin(a0)};
        Vec3 t1{rOut * std::cos(a1), yTop, rOut * std::sin(a1)};
        addQuad(m, b0, t0, t1, b1, floatOrange);
        addTri(m, {0.0f, yTop + 0.08f, 0.0f}, t1, t0, floatOrange);
    }

    addBox(m, {0.0f, 0.55f, 0.0f}, {0.14f, 0.35f, 0.14f}, towerYellow);
    addBox(m, {0.0f, 0.98f, 0.0f}, {0.20f, 0.16f, 0.20f}, beaconWhite);
    return m;
}

MeshData buildBargeMesh()
{
    MeshData m;
    const Vec3 pontoonDark {0.18f, 0.21f, 0.26f};
    const Vec3 deckSteel   {0.46f, 0.50f, 0.55f};
    const Vec3 f1Red       {0.88f, 0.10f, 0.10f};
    const Vec3 f1White     {0.95f, 0.96f, 0.97f};
    const Vec3 frameDark   {0.12f, 0.14f, 0.18f};
    const Vec3 lampGlow    {1.00f, 0.96f, 0.78f};

    // Twin pontoons + main barge deck
    addBox(m, {0.0f, -0.06f, -0.58f}, {1.80f, 0.14f, 0.24f}, pontoonDark);
    addBox(m, {0.0f, -0.06f,  0.58f}, {1.80f, 0.14f, 0.24f}, pontoonDark);
    addBox(m, {0.0f,  0.10f,  0.00f}, {1.85f, 0.06f, 0.84f}, deckSteel);

    // F1 red-and-white kerb bumpers
    for (int i = -2; i <= 2; ++i) {
        Vec3 c = (i % 2 == 0) ? f1Red : f1White;
        addBox(m, {static_cast<float>(i) * 0.65f, 0.18f,  0.80f}, {0.30f, 0.06f, 0.06f}, c);
        addBox(m, {static_cast<float>(i) * 0.65f, 0.18f, -0.80f}, {0.30f, 0.06f, 0.06f}, c);
    }

    // Twin steel support pylons
    addBox(m, {-1.05f, 0.85f, 0.0f}, {0.08f, 0.72f, 0.08f}, frameDark);
    addBox(m, { 1.05f, 0.85f, 0.0f}, {0.08f, 0.72f, 0.08f}, frameDark);

    // Large double-sided F1 billboard frame (tilted slightly upward for readability)
    addBox(m, {0.0f, 1.28f, 0.0f}, {1.76f, 0.72f, 0.06f}, frameDark);
    // Front (+Z) and Back (-Z) UV-mapped "APEX MARINE" banner (bottom half of atlas: v in [0.5, 1.0])
    addTexturedQuad(m,
        {-1.68f, 0.62f,  0.065f},
        { 1.68f, 0.62f,  0.065f},
        { 1.68f, 1.94f,  0.065f},
        {-1.68f, 1.94f,  0.065f},
        0.0f, 0.50f, 1.0f, 1.00f);
    addTexturedQuad(m,
        { 1.68f, 0.62f, -0.065f},
        {-1.68f, 0.62f, -0.065f},
        {-1.68f, 1.94f, -0.065f},
        { 1.68f, 1.94f, -0.065f},
        0.0f, 0.50f, 1.0f, 1.00f);

    // Top floodlights
    addBox(m, {-0.95f, 2.04f, 0.0f}, {0.18f, 0.04f, 0.14f}, lampGlow);
    addBox(m, { 0.95f, 2.04f, 0.0f}, {0.18f, 0.04f, 0.14f}, lampGlow);

    return m;
}

MeshData buildGantryMesh()
{
    MeshData m;
    const Vec3 frameDark {0.14f, 0.16f, 0.20f};
    const Vec3 f1Red     {0.88f, 0.10f, 0.10f};
    const Vec3 f1White   {0.95f, 0.96f, 0.97f};
    const Vec3 lampGlow  {1.00f, 0.96f, 0.78f};

    // Left & Right F1-kerb pylons straddling a wide water channel (z = -2.4 and +2.4)
    for (float side : {-2.40f, 2.40f}) {
        addBox(m, {0.0f, 0.08f, side}, {0.32f, 0.20f, 0.32f}, f1Red);
        addBox(m, {0.0f, 0.38f, side}, {0.26f, 0.12f, 0.26f}, f1White);
        addBox(m, {0.0f, 1.45f, side}, {0.14f, 1.10f, 0.14f}, frameDark);
    }

    // Overhead steel truss beam
    addBox(m, {0.0f, 2.55f, 0.0f}, {0.16f, 0.12f, 2.55f}, frameDark);

    // Large double-sided F1 header board ("IGNIS GP", top half of atlas: v in [0.0, 0.5])
    addBox(m, {0.0f, 2.05f, 0.0f}, {0.10f, 0.56f, 2.18f}, frameDark);
    // Facing +X and -X so boat sees it approaching from either direction
    addTexturedQuad(m,
        { 0.105f, 1.54f,  2.10f},
        { 0.105f, 1.54f, -2.10f},
        { 0.105f, 2.56f, -2.10f},
        { 0.105f, 2.56f,  2.10f},
        0.0f, 0.00f, 1.0f, 0.50f);
    addTexturedQuad(m,
        {-0.105f, 1.54f, -2.10f},
        {-0.105f, 1.54f,  2.10f},
        {-0.105f, 2.56f,  2.10f},
        {-0.105f, 2.56f, -2.10f},
        0.0f, 0.00f, 1.0f, 0.50f);

    // Start-gate red lights on top
    for (int i = -2; i <= 2; ++i) {
        addBox(m, {0.0f, 2.72f, static_cast<float>(i) * 0.45f}, {0.08f, 0.06f, 0.08f}, (i == 0) ? lampGlow : f1Red);
    }

    return m;
}
