#pragma once

#include <cstdint>
#include <vector>

struct BargeState {
    float x = 0.76f;
    float y = 0.24f;
    float anchorX = 0.76f;
    float anchorY = 0.24f;
    float angle = -0.25f;
    float heave = 0.44f;
    float pitch = 0.0f;
    float roll  = 0.0f;
};

struct SprayParticle {
    float x = 0.0f, y = 0.0f, z = 0.0f;
    float vx = 0.0f, vy = 0.0f, vz = 0.0f;
    float life = 0.0f, maxLife = 0.5f;
    float size = 0.012f;
};

struct BoatState {
    float x = 0.25f;      // normalized [0, 1]
    float y = 0.50f;      // normalized [0, 1]
    float vx = 0.0f;
    float vy = 0.0f;
    float angle = 0.0f;   // radians, 0 = +X
    float speed = 0.0f;
    float heave = 0.44f;
    float pitch = 0.0f;
    float roll  = 0.0f;
};

struct PlayerInput {
    bool forward  = false;
    bool backward = false;
    bool left     = false;
    bool right    = false;
};

enum class BrushTool : int {
    Splash = 0,
    RaiseTerrain = 1,
    CarveTerrain = 2,
};

// ---------------------------------------------------------------------------
// WaterSim — 2D virtual-pipe shallow-water simulation + playable boat & buoys.
// ---------------------------------------------------------------------------
class WaterSim {
public:
    static constexpr uint32_t GRID_W = 240;
    static constexpr uint32_t GRID_H = 180;

    WaterSim();

    void loadPreset(int presetIndex);
    int  presetIndex() const { return currentPreset; }
    const char* presetName() const;

    void step(float dt, const PlayerInput& input);

    // Interactive tools (u, v in [0, 1])
    void applySplash(float u, float v, float radiusNorm, float strength);
    void stirWater(float u, float v, float prevU, float prevV, float radiusNorm);
    void sculptTerrain(float u, float v, float radiusNorm, float deltaHeight);

    void toggleRain() { rainEnabled = !rainEnabled; }
    bool isRainEnabled() const { return rainEnabled; }

    // Pack (waterSurface, terrain, foam, depth) into R16G16B16A16_SFLOAT.
    void packRGBA16F(uint16_t* dst) const;

    const BoatState& boat() const { return boatState; }
    const BargeState& barge() const { return bargeState; }
    float sampleSurface(float u, float v) const;
    float buoyX() const { return buoyPosX; }
    float buoyY() const { return buoyPosY; }
    int   score() const { return playerScore; }
    int   laps() const { return lapCount; }
    float gantryX() const { return gantryPosX; }
    float gantryY() const { return gantryPosY; }
    const std::vector<SprayParticle>& particles() const { return sprayParticles; }
    void  emitSprayBurst(float u, float v, float height, int count, float speed);

private:
    struct Cell {
        float terrain = 0.0f;  // bed elevation
        float depth   = 0.0f;  // water column height >= 0
        float foam    = 0.0f;  // visual foam [0, 1]
        float fL = 0.0f, fR = 0.0f, fT = 0.0f, fB = 0.0f; // outflow fluxes
    };

    void stepShallowWater(float dt);
    void updateBoat(float dt, const PlayerInput& input);
    void updateParticles(float dt);
    void spawnBuoy();
    float sampleDepth(float u, float v) const;
    float sampleTerrain(float u, float v) const;

    std::vector<Cell> grid;
    BoatState boatState;
    BargeState bargeState;
    float buoyPosX = 0.72f;
    float buoyPosY = 0.50f;
    int   playerScore = 0;
    int   lapCount = 0;
    float gantryPosX = 0.30f;
    float gantryPosY = 0.45f;
    bool  wasLeftOfGantry = true;
    std::vector<SprayParticle> sprayParticles;
    int   currentPreset = 0;
    bool  rainEnabled = false;
    float rainAccum = 0.0f;
    uint32_t rngState = 0x12345678u;

    float nextRand01();
};
