#include "water_sim.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace {

constexpr float kSeaLevel = 0.44f;
constexpr float kHeightScale = 0.45f;

uint16_t floatToHalf(float value)
{
    uint32_t bits = 0;
    std::memcpy(&bits, &value, sizeof(bits));

    uint32_t sign = (bits >> 16) & 0x8000u;
    int32_t  exp  = static_cast<int32_t>((bits >> 23) & 0xFFu) - 127 + 15;
    uint32_t mant = bits & 0x7FFFFFu;

    if (exp <= 0) {
        if (exp < -10) return static_cast<uint16_t>(sign);
        mant = (mant | 0x800000u) >> (1 - exp);
        return static_cast<uint16_t>(sign | (mant >> 13));
    }
    if (exp >= 31) {
        return static_cast<uint16_t>(sign | 0x7C00u);
    }
    return static_cast<uint16_t>(sign | (static_cast<uint32_t>(exp) << 10) | (mant >> 13));
}

} // namespace

WaterSim::WaterSim()
{
    grid.resize(static_cast<size_t>(GRID_W) * GRID_H);
    loadPreset(0);
}

float WaterSim::nextRand01()
{
    rngState ^= rngState << 13;
    rngState ^= rngState >> 17;
    rngState ^= rngState << 5;
    return static_cast<float>(rngState & 0x00FFFFFFu) / static_cast<float>(0x01000000u);
}

const char* WaterSim::presetName() const
{
    switch (currentPreset) {
        case 0:  return "Archipelago";
        case 1:  return "Dam & Valley";
        default: return "Open Ocean";
    }
}

void WaterSim::loadPreset(int presetIndex)
{
    currentPreset = ((presetIndex % 3) + 3) % 3;
    std::fill(grid.begin(), grid.end(), Cell{});
    sprayParticles.clear();
    lapCount = 0;

    auto addGaussianIsland = [&](float cx, float cy, float rx, float ry, float height) {
        for (uint32_t y = 0; y < GRID_H; ++y) {
            float v = (static_cast<float>(y) + 0.5f) / static_cast<float>(GRID_H);
            for (uint32_t x = 0; x < GRID_W; ++x) {
                float u = (static_cast<float>(x) + 0.5f) / static_cast<float>(GRID_W);
                float dx = (u - cx) / rx;
                float dy = (v - cy) / ry;
                float d2 = dx * dx + dy * dy;
                if (d2 < 4.5f) {
                    auto& c = grid[static_cast<size_t>(y) * GRID_W + x];
                    c.terrain = std::max(c.terrain, height * std::exp(-d2 * 1.4f));
                }
            }
        }
    };

    // Base seabed
    for (auto& c : grid) {
        c.terrain = 0.14f;
    }

    if (currentPreset == 0) {
        // Archipelago: 3 scenic islands + shallow sandbars
        addGaussianIsland(0.50f, 0.34f, 0.14f, 0.16f, 0.78f);
        addGaussianIsland(0.36f, 0.68f, 0.13f, 0.14f, 0.72f);
        addGaussianIsland(0.74f, 0.64f, 0.15f, 0.17f, 0.80f);
        addGaussianIsland(0.56f, 0.52f, 0.08f, 0.09f, 0.52f);

        for (auto& c : grid) {
            c.depth = std::max(0.0f, kSeaLevel - c.terrain);
        }
        boatState = {0.16f, 0.45f, 0.0f, 0.0f, 0.0f, 0.0f};
        bargeState = {0.76f, 0.24f, 0.76f, 0.24f, -0.35f, kSeaLevel, 0.0f, 0.0f};
        gantryPosX = 0.30f; gantryPosY = 0.45f; wasLeftOfGantry = true;
    } else if (currentPreset == 1) {
        // Dam & Valley: elevated reservoir on left held back by a sand dam
        for (uint32_t y = 0; y < GRID_H; ++y) {
            float v = (static_cast<float>(y) + 0.5f) / static_cast<float>(GRID_H);
            for (uint32_t x = 0; x < GRID_W; ++x) {
                float u = (static_cast<float>(x) + 0.5f) / static_cast<float>(GRID_W);
                auto& c = grid[static_cast<size_t>(y) * GRID_W + x];

                // Dam wall around u = 0.42
                float damDist = std::abs(u - 0.42f);
                if (damDist < 0.045f) {
                    float t = 1.0f - damDist / 0.045f;
                    c.terrain = 0.16f + 0.56f * t * t;
                }
                // Valley side walls
                if (v < 0.10f || v > 0.90f) {
                    c.terrain = std::max(c.terrain, 0.68f);
                }

                // High reservoir on left, shallow pool on right
                if (u < 0.39f) {
                    c.depth = std::max(0.0f, 0.58f - c.terrain);
                } else if (u > 0.45f) {
                    c.depth = std::max(0.0f, 0.25f - c.terrain);
                }
            }
        }
        boatState = {0.22f, 0.50f, 0.0f, 0.0f, 0.0f, 0.0f};
        bargeState = {0.72f, 0.28f, 0.72f, 0.28f, -0.20f, 0.25f, 0.0f, 0.0f};
        gantryPosX = 0.28f; gantryPosY = 0.50f; wasLeftOfGantry = true;
    } else {
        // Open Ocean with a small central atoll
        addGaussianIsland(0.52f, 0.50f, 0.08f, 0.10f, 0.68f);
        for (auto& c : grid) {
            c.depth = std::max(0.0f, kSeaLevel - c.terrain);
        }
        boatState = {0.20f, 0.50f, 0.0f, 0.0f, 0.0f, 0.0f};
        bargeState = {0.76f, 0.26f, 0.76f, 0.26f, -0.30f, kSeaLevel, 0.0f, 0.0f};
        gantryPosX = 0.34f; gantryPosY = 0.50f; wasLeftOfGantry = true;
    }

    spawnBuoy();
}

void WaterSim::step(float dt, const PlayerInput& input)
{
    dt = std::clamp(dt, 0.001f, 0.033f);

    if (rainEnabled) {
        rainAccum += dt * 18.0f;
        while (rainAccum >= 1.0f) {
            rainAccum -= 1.0f;
            float rx = 0.04f + 0.92f * nextRand01();
            float ry = 0.04f + 0.92f * nextRand01();
            applySplash(rx, ry, 0.015f, -0.055f);
        }
    }

    // Multiple substeps keep shallow-water waves crisp and stable
    constexpr int kSubsteps = 3;
    float subDt = dt / static_cast<float>(kSubsteps);
    for (int s = 0; s < kSubsteps; ++s) {
        stepShallowWater(subDt);
    }

    updateBoat(dt, input);
    updateParticles(dt);
}

void WaterSim::stepShallowWater(float dt)
{
    constexpr float kGravity = 26.0f;
    constexpr float kDamping = 0.992f;
    constexpr float kPipeFactor = 1.0f;

    // 1. Update outflow fluxes from surface height differences
    for (uint32_t y = 0; y < GRID_H; ++y) {
        for (uint32_t x = 0; x < GRID_W; ++x) {
            size_t idx = static_cast<size_t>(y) * GRID_W + x;
            Cell& c = grid[idx];
            if (c.depth <= 1e-5f) {
                c.fL = c.fR = c.fT = c.fB = 0.0f;
                continue;
            }

            float hC = c.terrain + c.depth;
            auto calcFlux = [&](float oldF, uint32_t nx, uint32_t ny, bool valid) -> float {
                if (!valid) return 0.0f;
                const Cell& n = grid[static_cast<size_t>(ny) * GRID_W + nx];
                float dh = hC - (n.terrain + n.depth);
                float nf = std::max(0.0f, oldF * kDamping + dt * kGravity * dh);
                return nf;
            };

            c.fL = calcFlux(c.fL, x > 0 ? x - 1 : 0, y, x > 0);
            c.fR = calcFlux(c.fR, x + 1, y, x + 1 < GRID_W);
            c.fT = calcFlux(c.fT, x, y > 0 ? y - 1 : 0, y > 0);
            c.fB = calcFlux(c.fB, x, y + 1, y + 1 < GRID_H);

            float sumOut = (c.fL + c.fR + c.fT + c.fB) * dt * kPipeFactor;
            if (sumOut > c.depth && sumOut > 1e-7f) {
                float k = c.depth / sumOut;
                c.fL *= k;
                c.fR *= k;
                c.fT *= k;
                c.fB *= k;
            }
        }
    }

    // 2. Apply net flux to water depth + update foam
    for (uint32_t y = 0; y < GRID_H; ++y) {
        for (uint32_t x = 0; x < GRID_W; ++x) {
            size_t idx = static_cast<size_t>(y) * GRID_W + x;
            Cell& c = grid[idx];

            float inFlow = 0.0f;
            if (x > 0)          inFlow += grid[idx - 1].fR;
            if (x + 1 < GRID_W) inFlow += grid[idx + 1].fL;
            if (y > 0)          inFlow += grid[idx - GRID_W].fB;
            if (y + 1 < GRID_H) inFlow += grid[idx + GRID_W].fT;

            float outFlow = c.fL + c.fR + c.fT + c.fB;
            float net = (inFlow - outFlow) * dt * kPipeFactor;
            c.depth = std::max(0.0f, c.depth + net);

            // Turbulence / wave-crest foam
            float flowEnergy = (inFlow + outFlow) * 0.25f;
            float targetFoam = std::clamp((flowEnergy - 0.10f) * 2.2f, 0.0f, 1.0f);
            c.foam = std::max(c.foam * std::exp(-dt * 2.8f), targetFoam);
        }
    }
}

void WaterSim::updateBoat(float dt, const PlayerInput& input)
{
    constexpr float kTurnSpeed = 3.2f;
    constexpr float kThrust    = 0.55f;
    constexpr float kDrag      = 2.6f;

    if (input.left)  boatState.angle -= kTurnSpeed * dt;
    if (input.right) boatState.angle += kTurnSpeed * dt;

    float fx = std::cos(boatState.angle);
    float fy = std::sin(boatState.angle);

    float accel = 0.0f;
    if (input.forward)  accel += kThrust;
    if (input.backward) accel -= kThrust * 0.55f;

    boatState.vx += fx * accel * dt;
    boatState.vy += fy * accel * dt;

    // Water surface slope pushes the boat (surfing waves / currents)
    float eps = 1.0f / static_cast<float>(GRID_W);
    float hL = sampleSurface(boatState.x - eps, boatState.y);
    float hR = sampleSurface(boatState.x + eps, boatState.y);
    float hD = sampleSurface(boatState.x, boatState.y - eps);
    float hU = sampleSurface(boatState.x, boatState.y + eps);
    boatState.vx += (hL - hR) * 2.2f * dt;
    boatState.vy += (hD - hU) * 2.2f * dt;

    // Water drag
    float damp = std::exp(-kDrag * dt);
    boatState.vx *= damp;
    boatState.vy *= damp;

    float nextX = std::clamp(boatState.x + boatState.vx * dt, 0.025f, 0.975f);
    float nextY = std::clamp(boatState.y + boatState.vy * dt, 0.025f, 0.975f);

    // Collide gently with dry land / islands
    if (sampleDepth(nextX, nextY) > 0.02f) {
        boatState.x = nextX;
        boatState.y = nextY;
    } else {
        // Slide along whichever axis stays wet
        if (sampleDepth(nextX, boatState.y) > 0.02f) {
            boatState.x = nextX;
            boatState.vy *= -0.3f;
        } else if (sampleDepth(boatState.x, nextY) > 0.02f) {
            boatState.y = nextY;
            boatState.vx *= -0.3f;
        } else {
            boatState.vx *= -0.4f;
            boatState.vy *= -0.4f;
        }
    }

    boatState.speed = std::hypot(boatState.vx, boatState.vy);

    // 4-point hull buoyancy sampling for realistic heave, pitch, and roll
    float rx = -fy;
    float ry =  fx;
    float hBow   = sampleSurface(boatState.x + fx * 0.024f, boatState.y + fy * 0.024f);
    float hStern = sampleSurface(boatState.x - fx * 0.024f, boatState.y - fy * 0.024f);
    float hStbd  = sampleSurface(boatState.x + rx * 0.012f, boatState.y + ry * 0.012f);
    float hPort  = sampleSurface(boatState.x - rx * 0.012f, boatState.y - ry * 0.012f);

    float targetHeave = 0.25f * (hBow + hStern + hStbd + hPort);
    float targetPitch = std::clamp((hBow - hStern) * 9.0f + (input.forward ? 0.07f : (input.backward ? -0.05f : 0.0f)), -0.45f, 0.45f);
    float turnLean    = ((input.left ? -1.0f : 0.0f) + (input.right ? 1.0f : 0.0f)) * std::clamp(boatState.speed * 1.4f, 0.0f, 0.28f);
    float targetRoll  = std::clamp((hPort - hStbd) * 9.0f + turnLean, -0.50f, 0.50f);

    float blend = 1.0f - std::exp(-10.0f * dt);
    boatState.heave += (targetHeave - boatState.heave) * blend;
    boatState.pitch += (targetPitch - boatState.pitch) * blend;
    boatState.roll  += (targetRoll  - boatState.roll)  * blend;

    // Inject bow wave + wake behind boat
    if (boatState.speed > 0.015f) {
        float wakeStrength = std::clamp(boatState.speed * 0.28f, 0.01f, 0.08f);
        applySplash(boatState.x + fx * 0.014f, boatState.y + fy * 0.014f, 0.018f, wakeStrength * dt * 20.0f);
        applySplash(boatState.x - fx * 0.018f, boatState.y - fy * 0.018f, 0.022f, -wakeStrength * dt * 16.0f);

        // Add wake foam
        int gx = static_cast<int>((boatState.x - fx * 0.016f) * GRID_W);
        int gy = static_cast<int>((boatState.y - fy * 0.016f) * GRID_H);
        if (gx >= 1 && gx + 1 < static_cast<int>(GRID_W) && gy >= 1 && gy + 1 < static_cast<int>(GRID_H)) {
            for (int dy = -1; dy <= 1; ++dy) {
                for (int dx = -1; dx <= 1; ++dx) {
                    Cell& c = grid[static_cast<size_t>(gy + dy) * GRID_W + (gx + dx)];
                    if (c.depth > 0.01f) {
                        c.foam = std::min(1.0f, c.foam + std::clamp(boatState.speed * 2.5f, 0.0f, 0.6f));
                    }
                }
            }
        }
    }

    // Update anchored billboard barge buoyancy (4-point wave sampling)
    {
        float bfx = std::cos(bargeState.angle);
        float bfy = std::sin(bargeState.angle);
        float brx = -bfy;
        float bry =  bfx;
        float bhF = sampleSurface(bargeState.x + bfx * 0.032f, bargeState.y + bfy * 0.032f);
        float bhB = sampleSurface(bargeState.x - bfx * 0.032f, bargeState.y - bfy * 0.032f);
        float bhR = sampleSurface(bargeState.x + brx * 0.018f, bargeState.y + bry * 0.018f);
        float bhL = sampleSurface(bargeState.x - brx * 0.018f, bargeState.y - bry * 0.018f);

        float bBlend = 1.0f - std::exp(-6.0f * dt);
        bargeState.heave += (0.25f * (bhF + bhB + bhR + bhL) - bargeState.heave) * bBlend;
        bargeState.pitch += (std::clamp((bhF - bhB) * 6.0f, -0.25f, 0.25f) - bargeState.pitch) * bBlend;
        bargeState.roll  += (std::clamp((bhL - bhR) * 6.0f, -0.25f, 0.25f) - bargeState.roll)  * bBlend;

        // Boat vs barge soft bumper collision
        float aspect = static_cast<float>(GRID_W) / GRID_H;
        float dx = (boatState.x - bargeState.x) * aspect;
        float dy = (boatState.y - bargeState.y);
        float dist = std::hypot(dx, dy);
        constexpr float kMinDist = 0.068f;
        if (dist < kMinDist && dist > 1e-5f) {
            float nx = dx / dist;
            float ny = dy / dist;
            float push = (kMinDist - dist);
            boatState.x += (nx / aspect) * push;
            boatState.y += ny * push;
            boatState.vx += nx * 0.12f;
            boatState.vy += ny * 0.12f;
            applySplash(boatState.x, boatState.y, 0.025f, -0.04f);
        }
    }

    // Emit continuous bow & stern spray when moving
    if (boatState.speed > 0.045f && sprayParticles.size() < 480) {
        int emitCount = (boatState.speed > 0.14f) ? 3 : 1;
        for (int i = 0; i < emitCount; ++i) {
            float side = (nextRand01() > 0.5f) ? 1.0f : -1.0f;
            float u = boatState.x - fx * 0.022f + (-fy) * side * 0.008f;
            float v = boatState.y - fy * 0.022f + ( fx) * side * 0.008f;
            float wx = (u - 0.5f) * 2.6666667f;
            float wz = (v - 0.5f) * 2.0f;
            float wy = boatState.heave * kHeightScale + 0.01f;
            float spd = 0.16f + boatState.speed * 0.9f;
            SprayParticle sp;
            sp.x = wx; sp.y = wy; sp.z = wz;
            sp.vx = (-fx * 0.6f + (-fy) * side * 0.5f + (nextRand01() - 0.5f) * 0.4f) * spd;
            sp.vy = (0.35f + nextRand01() * 0.45f) * spd;
            sp.vz = (-fy * 0.6f + ( fx) * side * 0.5f + (nextRand01() - 0.5f) * 0.4f) * spd;
            sp.maxLife = 0.35f + nextRand01() * 0.25f;
            sp.life = sp.maxLife;
            sp.size = 0.008f + nextRand01() * 0.007f;
            sprayParticles.push_back(sp);
        }
    }

    // Check F1 gantry gate crossing
    bool nowLeft = (boatState.x < gantryPosX);
    if (nowLeft != wasLeftOfGantry) {
        wasLeftOfGantry = nowLeft;
        if (std::abs(boatState.y - gantryPosY) < 0.15f) {
            ++lapCount;
            emitSprayBurst(gantryPosX, gantryPosY - 0.12f, kSeaLevel, 18, 0.38f);
            emitSprayBurst(gantryPosX, gantryPosY + 0.12f, kSeaLevel, 18, 0.38f);
        }
    }

    // Check buoy collection
    float bdx = (boatState.x - buoyPosX) * (static_cast<float>(GRID_W) / GRID_H);
    float bdy = (boatState.y - buoyPosY);
    if (bdx * bdx + bdy * bdy < 0.036f * 0.036f) {
        ++playerScore;
        emitSprayBurst(buoyPosX, buoyPosY, sampleSurface(buoyPosX, buoyPosY), 28, 0.45f);
        applySplash(buoyPosX, buoyPosY, 0.045f, -0.14f);
        spawnBuoy();
    }
}

void WaterSim::spawnBuoy()
{
    for (int attempt = 0; attempt < 80; ++attempt) {
        float u = 0.08f + 0.84f * nextRand01();
        float v = 0.10f + 0.80f * nextRand01();
        if (sampleDepth(u, v) > 0.08f) {
            float dx = u - boatState.x;
            float dy = v - boatState.y;
            if (dx * dx + dy * dy > 0.04f) {
                buoyPosX = u;
                buoyPosY = v;
                return;
            }
        }
    }
    buoyPosX = 0.50f;
    buoyPosY = 0.50f;
}

void WaterSim::applySplash(float u, float v, float radiusNorm, float strength)
{
    int cx = static_cast<int>(u * GRID_W);
    int cy = static_cast<int>(v * GRID_H);
    int rx = std::max(1, static_cast<int>(radiusNorm * GRID_W));
    int ry = std::max(1, static_cast<int>(radiusNorm * GRID_H));

    for (int dy = -ry; dy <= ry; ++dy) {
        int y = cy + dy;
        if (y < 0 || y >= static_cast<int>(GRID_H)) continue;
        for (int dx = -rx; dx <= rx; ++dx) {
            int x = cx + dx;
            if (x < 0 || x >= static_cast<int>(GRID_W)) continue;

            float nx = static_cast<float>(dx) / static_cast<float>(rx);
            float ny = static_cast<float>(dy) / static_cast<float>(ry);
            float r2 = nx * nx + ny * ny;
            if (r2 > 1.0f) continue;

            Cell& c = grid[static_cast<size_t>(y) * GRID_W + x];
            if (c.depth <= 0.002f && strength < 0.0f) continue;

            float falloff = 1.0f - r2;
            c.depth = std::max(0.0f, c.depth + strength * falloff * falloff);
            c.foam  = std::min(1.0f, c.foam + std::abs(strength) * 2.5f * falloff);
        }
    }
}

void WaterSim::stirWater(float u, float v, float prevU, float prevV, float radiusNorm)
{
    float du = u - prevU;
    float dv = v - prevV;
    float dist = std::hypot(du, dv);
    if (dist < 1e-4f) {
        applySplash(u, v, radiusNorm, -0.045f);
        return;
    }

    // Push a trough behind and crest ahead along cursor motion
    applySplash(u, v, radiusNorm * 0.85f, -0.055f);
    applySplash(u + du * 0.6f, v + dv * 0.6f, radiusNorm * 0.75f, 0.045f);
}

void WaterSim::sculptTerrain(float u, float v, float radiusNorm, float deltaHeight)
{
    int cx = static_cast<int>(u * GRID_W);
    int cy = static_cast<int>(v * GRID_H);
    int rx = std::max(1, static_cast<int>(radiusNorm * GRID_W));
    int ry = std::max(1, static_cast<int>(radiusNorm * GRID_H));

    for (int dy = -ry; dy <= ry; ++dy) {
        int y = cy + dy;
        if (y < 0 || y >= static_cast<int>(GRID_H)) continue;
        for (int dx = -rx; dx <= rx; ++dx) {
            int x = cx + dx;
            if (x < 0 || x >= static_cast<int>(GRID_W)) continue;

            float nx = static_cast<float>(dx) / static_cast<float>(rx);
            float ny = static_cast<float>(dy) / static_cast<float>(ry);
            float r2 = nx * nx + ny * ny;
            if (r2 > 1.0f) continue;

            Cell& c = grid[static_cast<size_t>(y) * GRID_W + x];
            float falloff = 1.0f - r2;
            c.terrain = std::clamp(c.terrain + deltaHeight * falloff, 0.05f, 0.95f);
        }
    }
}

float WaterSim::sampleSurface(float u, float v) const
{
    uint32_t x = static_cast<uint32_t>(std::clamp(static_cast<int>(u * GRID_W), 0, static_cast<int>(GRID_W) - 1));
    uint32_t y = static_cast<uint32_t>(std::clamp(static_cast<int>(v * GRID_H), 0, static_cast<int>(GRID_H) - 1));
    const Cell& c = grid[static_cast<size_t>(y) * GRID_W + x];
    return c.terrain + c.depth;
}

float WaterSim::sampleDepth(float u, float v) const
{
    uint32_t x = static_cast<uint32_t>(std::clamp(static_cast<int>(u * GRID_W), 0, static_cast<int>(GRID_W) - 1));
    uint32_t y = static_cast<uint32_t>(std::clamp(static_cast<int>(v * GRID_H), 0, static_cast<int>(GRID_H) - 1));
    return grid[static_cast<size_t>(y) * GRID_W + x].depth;
}

float WaterSim::sampleTerrain(float u, float v) const
{
    uint32_t x = static_cast<uint32_t>(std::clamp(static_cast<int>(u * GRID_W), 0, static_cast<int>(GRID_W) - 1));
    uint32_t y = static_cast<uint32_t>(std::clamp(static_cast<int>(v * GRID_H), 0, static_cast<int>(GRID_H) - 1));
    return grid[static_cast<size_t>(y) * GRID_W + x].terrain;
}

void WaterSim::packRGBA16F(uint16_t* dst) const
{
    const size_t n = grid.size();
    for (size_t i = 0; i < n; ++i) {
        const Cell& c = grid[i];
        dst[i * 4 + 0] = floatToHalf(c.terrain + c.depth);
        dst[i * 4 + 1] = floatToHalf(c.terrain);
        dst[i * 4 + 2] = floatToHalf(c.foam);
        dst[i * 4 + 3] = floatToHalf(c.depth);
    }
}

void WaterSim::emitSprayBurst(float u, float v, float height, int count, float speed)
{
    float wx = (u - 0.5f) * 2.6666667f;
    float wz = (v - 0.5f) * 2.0f;
    float wy = height * kHeightScale + 0.012f;

    for (int i = 0; i < count && sprayParticles.size() < 512; ++i) {
        float ang = nextRand01() * 6.2831853f;
        float rad = 0.35f + nextRand01() * 0.65f;
        SprayParticle sp;
        sp.x = wx; sp.y = wy; sp.z = wz;
        sp.vx = std::cos(ang) * rad * speed;
        sp.vy = (0.65f + nextRand01() * 0.85f) * speed;
        sp.vz = std::sin(ang) * rad * speed;
        sp.maxLife = 0.40f + nextRand01() * 0.35f;
        sp.life = sp.maxLife;
        sp.size = 0.010f + nextRand01() * 0.010f;
        sprayParticles.push_back(sp);
    }
}

void WaterSim::updateParticles(float dt)
{
    constexpr float kGravity = -1.75f;
    size_t writeIdx = 0;
    for (size_t i = 0; i < sprayParticles.size(); ++i) {
        SprayParticle& sp = sprayParticles[i];
        sp.life -= dt;
        if (sp.life <= 0.0f) continue;

        sp.vy += kGravity * dt;
        sp.x  += sp.vx * dt;
        sp.y  += sp.vy * dt;
        sp.z  += sp.vz * dt;

        if (sp.y < 0.0f) continue;
        sprayParticles[writeIdx++] = sp;
    }
    sprayParticles.resize(writeIdx);
}
