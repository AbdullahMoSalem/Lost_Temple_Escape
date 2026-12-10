// Lost Temple Escape
// DMET502 Computer Graphics Project 6–12
// Features:
// - 2 Levels (Jungle + Temple)
// - First-person / Third-person camera
// - Rolling boulder trap, collapsing bridge
// - Keys + altar, lava pit, moving walls, pressure plates
// - Textures, dynamic lighting, HUD, and sound effects
// Controls:
//   WASD = move, Space = jump, Shift = sprint
//   Right mouse = switch camera, P = interact, R = respawn, ESC = quit

#include <cmath>
#include <cstdlib>
#include <cstdio>
#include <GLUT/glut.h>

// ---- AUDIO (Windows PlaySound) ----
#ifdef _WIN32
#include <windows.h>
#include <mmsystem.h>
#pragma comment(lib, "winmm.lib")

inline void PlaySoundFile(const char *filename)
{
    PlaySoundA(filename, NULL, SND_ASYNC | SND_FILENAME);
}
#else
// On non-Windows, do nothing (no sound)
inline void PlaySoundFile(const char *filename) { (void)filename; }
#endif

// -------------------- GAME STATE --------------------

enum CameraMode
{
    FIRST_PERSON,
    THIRD_PERSON
};
enum LevelID
{
    LEVEL1_JUNGLE,
    LEVEL2_TEMPLE
};

struct Vec3
{
    float x, y, z;
};

struct Player
{
    Vec3 position;  // x,z = horizontal, y = height
    Vec3 direction; // normalized view direction
    float speed;
    bool onGround;
    float verticalVelocity; // for jump
};

Player player;
CameraMode currentCamera = THIRD_PERSON;
LevelID currentLevel = LEVEL1_JUNGLE;
bool gameWon = false; // for golden light / HUD

// Input state for smooth movement
bool keyW = false, keyA = false, keyS = false, keyD = false;
bool keyShift = false;
bool interactRequest = false; // NEW: set by left-click

// Timing
int lastTimeMs = 0;
float globalTime = 0.0f; // seconds

// -------------------- LEVEL 1 OBJECTS --------------------

// Keys
struct KeyObject
{
    Vec3 position;
    bool collected;  // fully gone (after animation)
    bool picked;     // in scale-up animation
    float rotation;  // spin
    float scale;     // grow effect
    float hoverTime; // time hovering near key for auto-pickup
};

const int KEY_COUNT = 5;
KeyObject keys[KEY_COUNT];

// Boulder trap
struct Boulder
{
    Vec3 position;
    float radius;
    Vec3 direction; // normalized
    float speed;    // units per second
    float startZ;   // reset position
    float endZ;     // where it respawns
};

Boulder boulder;

// Gate in front of temple entrance
struct Gate
{
    Vec3 position; // base center on the ground
    float width;
    float height;
    bool opening;     // started opening animation
    float openOffset; // how much it moved up
    // Enclosure that prevents accessing the gate from behind/sides
    bool enclosureActive;
    float enclosureHalfW;
    float enclosureHalfD;
    float enclosureHeight;
    float enclosureOffset; // how much it has risen
};

Gate gate;

// Unstable wooden rope bridge (Level 1)
struct Bridge
{
    Vec3 center;
    float length;
    float width;
    bool broken;
    float fallProgress; // 0..90 degrees (tilt animation)
};

Bridge bridge;

// -------------------- LEVEL 2 OBJECTS --------------------

// Pressure plates
struct PressurePlate
{
    Vec3 position;
    bool activated;
    float pressAmount; // how much it sinks when pressed
};

const int PLATE_COUNT = 3;
PressurePlate plates[PLATE_COUNT];

// Simple rectangular lava pit in XZ plane
struct LavaPit
{
    float minX, maxX;
    float minZ, maxZ;
};

LavaPit lavaPit;

// Inner temple door (final target)
struct TempleDoor
{
    Vec3 position;
    float width;
    float height;
    bool opening;
    float openOffset;
};

TempleDoor innerDoor;

// Torches (geometry) in temple
struct Torch
{
    Vec3 position;
    float height;
};

const int TORCH_COUNT = 3;
Torch torches[TORCH_COUNT];

// Key altar slots (visual)
struct AltarSlot
{
    Vec3 position;
    bool hasKey; // whether a key has been placed here
};

const int ALTAR_SLOT_COUNT = 5;
AltarSlot altarSlots[ALTAR_SLOT_COUNT];

// Moving wall traps
struct MovingWall
{
    Vec3 basePos; // center when offset = 0
    float width;
    float height;
    float depth;
    float amplitude; // movement range along X
    float speed;     // oscillation speed
};

const int MOVING_WALL_COUNT = 2;
MovingWall movingWalls[MOVING_WALL_COUNT];

// -------------------- TEXTURES --------------------

GLuint texGrass = 0;
GLuint texStone = 0;
GLuint texLava = 0;

void createCheckerTexture(GLuint &texId,
                          unsigned char r1, unsigned char g1, unsigned char b1,
                          unsigned char r2, unsigned char g2, unsigned char b2)
{
    const int S = 64;
    static unsigned char data[S][S][3];

    for (int i = 0; i < S; ++i)
    {
        for (int j = 0; j < S; ++j)
        {
            int c = ((i / 8) & 1) ^ ((j / 8) & 1);
            unsigned char r = c ? r1 : r2;
            unsigned char g = c ? g1 : g2;
            unsigned char b = c ? b1 : b2;
            data[i][j][0] = r;
            data[i][j][1] = g;
            data[i][j][2] = b;
        }
    }

    glGenTextures(1, &texId);
    glBindTexture(GL_TEXTURE_2D, texId);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, S, S, 0, GL_RGB, GL_UNSIGNED_BYTE, data);
}

void initTextures()
{
    // Grass: light green / dark green
    createCheckerTexture(texGrass, 60, 140, 60, 20, 80, 20);
    // Stone: mid gray / dark gray
    createCheckerTexture(texStone, 150, 150, 160, 80, 80, 90);
    // Lava: orange / red
    createCheckerTexture(texLava, 255, 80, 0, 180, 0, 0);
}

// -------------------- CAMERA SETUP --------------------

void setCamera()
{
    Vec3 eye = player.position;
    Vec3 target{
        player.position.x + player.direction.x,
        player.position.y + player.direction.y,
        player.position.z + player.direction.z};

    if (currentCamera == FIRST_PERSON)
    {
        // Raise eye to about eye level (0.9 units up from player position)
        eye.y += 0.9f;
        target.y += 0.9f;
    }
    else // THIRD_PERSON
    {
        const float distBehind = 5.0f;
        const float heightUp = 2.0f;

        eye.x -= player.direction.x * distBehind;
        eye.z -= player.direction.z * distBehind;
        eye.y += heightUp;
    }

    gluLookAt(
        eye.x, eye.y, eye.z,
        target.x, target.y, target.z,
        0.0f, 1.0f, 0.0f);
}

// -------------------- UPDATE HELPERS --------------------

void resetPlayerLevel1AfterBoulder()
{
    printf("Respawning at jungle start...\n");
    player.position = {0.0f, 0.0f, 5.0f};
    player.verticalVelocity = 0.0f;
    player.onGround = true;
}

void resetPlayerLevel2()
{
    printf("Fell in lava or trap! Respawning inside temple...\n");
    player.position = {0.0f, 0.0f, 10.0f}; // start position inside temple
    player.verticalVelocity = 0.0f;
    player.onGround = true;
}

// -------------------- PLAYER UPDATE (both levels) --------------------

void updatePlayer(float dt)
{
    float baseSpeed = 5.0f; // units per second
    float sprintBonus = keyShift ? 2.0f : 0.0f;
    float moveSpeed = (baseSpeed + sprintBonus) * dt;

    // Movement in XZ plane
    Vec3 forward = player.direction;
    forward.y = 0.0f;
    float len = std::sqrt(forward.x * forward.x + forward.z * forward.z);
    if (len > 0.0001f)
    {
        forward.x /= len;
        forward.z /= len;
    }
    Vec3 right{-forward.z, 0.0f, forward.x};

    if (keyW)
    {
        player.position.x += forward.x * moveSpeed;
        player.position.z += forward.z * moveSpeed;
    }
    if (keyS)
    {
        player.position.x -= forward.x * moveSpeed;
        player.position.z -= forward.z * moveSpeed;
    }
    if (keyA)
    {
        player.position.x -= right.x * moveSpeed;
        player.position.z -= right.z * moveSpeed;
    }
    if (keyD)
    {
        player.position.x += right.x * moveSpeed;
        player.position.z += right.z * moveSpeed;
    }

    // Clamp world
    if (player.position.x > 48)
        player.position.x = 48;
    if (player.position.x < -48)
        player.position.x = -48;
    if (player.position.z > 48)
        player.position.z = 48;
    if (player.position.z < -48)
        player.position.z = -48;

    // Gravity + jump
    const float gravity = -9.8f;
    player.verticalVelocity += gravity * dt;
    player.position.y += player.verticalVelocity * dt;

    if (player.position.y <= 0.0f)
    {
        player.position.y = 0.0f;
        player.verticalVelocity = 0.0f;
        player.onGround = true;
    }
}

// -------------------- SOUND WRAPPERS --------------------

void playKeyPickupSound()
{
    PlaySoundFile("key_pickup.wav");
}

void playGateOpenSound()
{
    PlaySoundFile("gate_open.wav");
}

void playFinalDoorOpenSound()
{
    PlaySoundFile("final_door_open.wav");
}

// -------------------- LEVEL 1 UPDATE --------------------

void updateLevel1(float dt)
{
    Vec3 oldPos = player.position;
    updatePlayer(dt);

    float templeX = gate.position.x;
    float templeZ = gate.position.z;
    float playerRadius = 0.8f;
    float columnRadius = 0.65f;

    // --- COLUMN COLLISIONS (Greek Colonnade Left & Right) ---
    float columnHeight = 16.5f; // 3x player height
    for (int i = 0; i < 4; i++)
    {
        // Left columns
        float colXLeft = templeX - 8.0f;
        float colZ = templeZ - 12.0f + i * 3.0f;

        float dxLeft = player.position.x - colXLeft;
        float dzLeft = player.position.z - colZ;
        float distLeft = std::sqrt(dxLeft * dxLeft + dzLeft * dzLeft);

        if (distLeft < playerRadius + columnRadius)
        {
            // Push player out
            float angle = std::atan2(dzLeft, dxLeft);
            player.position.x = colXLeft + std::cos(angle) * (playerRadius + columnRadius);
            player.position.z = colZ + std::sin(angle) * (playerRadius + columnRadius);
        }

        // Right columns
        float colXRight = templeX + 8.0f;
        float dxRight = player.position.x - colXRight;
        float dzRight = player.position.z - colZ;
        float distRight = std::sqrt(dxRight * dxRight + dzRight * dzRight);

        if (distRight < playerRadius + columnRadius)
        {
            // Push player out
            float angle = std::atan2(dzRight, dxRight);
            player.position.x = colXRight + std::cos(angle) * (playerRadius + columnRadius);
            player.position.z = colZ + std::sin(angle) * (playerRadius + columnRadius);
        }
    }

    // --- GATEWAY COLUMNS COLLISION ---
    for (int side = -1; side <= 1; side += 2)
    {
        float gateColX = templeX + side * 4.0f;
        float gateColZ = templeZ - 25.0f;

        float dxGate = player.position.x - gateColX;
        float dzGate = player.position.z - gateColZ;
        float distGate = std::sqrt(dxGate * dxGate + dzGate * dzGate);

        if (distGate < playerRadius + columnRadius)
        {
            float angle = std::atan2(dzGate, dxGate);
            player.position.x = gateColX + std::cos(angle) * (playerRadius + columnRadius);
            player.position.z = gateColZ + std::sin(angle) * (playerRadius + columnRadius);
        }
    }

    // --- AZTEC PYRAMID COLLISION ---
    float pyramidX = templeX;
    float pyramidZ = templeZ - 5.0f;
    float pyramidRadius = 3.5f;

    float dxPyram = player.position.x - pyramidX;
    float dzPyram = player.position.z - pyramidZ;
    float distPyram = std::sqrt(dxPyram * dxPyram + dzPyram * dzPyram);

    if (distPyram < playerRadius + pyramidRadius)
    {
        float angle = std::atan2(dzPyram, dxPyram);
        player.position.x = pyramidX + std::cos(angle) * (playerRadius + pyramidRadius);
        player.position.z = pyramidZ + std::sin(angle) * (playerRadius + pyramidRadius);
    }

    // --- OBELISK COLLISION ---
    float obeliskRadius = 0.7f;
    for (int side = -1; side <= 1; side += 2)
    {
        float obeliskX = templeX + side * 5.0f;
        float obeliskZ = templeZ + 3.0f;

        float dxObe = player.position.x - obeliskX;
        float dzObe = player.position.z - obeliskZ;
        float distObe = std::sqrt(dxObe * dxObe + dzObe * dzObe);

        if (distObe < playerRadius + obeliskRadius)
        {
            float angle = std::atan2(dzObe, dxObe);
            player.position.x = obeliskX + std::cos(angle) * (playerRadius + obeliskRadius);
            player.position.z = obeliskZ + std::sin(angle) * (playerRadius + obeliskRadius);
        }
    }

    // --- Unstable bridge trigger ---
    float halfL = bridge.length * 0.5f;
    float halfW = bridge.width * 0.5f;

    bool onBridge =
        (player.position.x > bridge.center.x - halfW &&
         player.position.x < bridge.center.x + halfW &&
         player.position.z > bridge.center.z - halfL &&
         player.position.z < bridge.center.z + halfL);

    // First time you step on it -> break & respawn
    if (!bridge.broken && onBridge)
    {
        bridge.broken = true;
        bridge.fallProgress = 0.0f;
        printf("The rope bridge collapses!\n");
        resetPlayerLevel1AfterBoulder();
    }

    // Bridge falling animation (tilting down)
    if (bridge.broken && bridge.fallProgress < 90.0f)
    {
        bridge.fallProgress += 90.0f * dt; // ~1 second drop
        if (bridge.fallProgress > 90.0f)
            bridge.fallProgress = 90.0f;
    }

    // --- Gate blocking (collision while closed) + enclosure blocking ---
    bool gateFullyOpen = (gate.opening && gate.openOffset >= gate.height - 0.1f);
    bool gateClosed = !gateFullyOpen;

    if (gateClosed)
    {
        float halfWg = gate.width / 2.0f;
        bool insideX = (player.position.x > gate.position.x - halfWg) &&
                       (player.position.x < gate.position.x + halfWg);

        if (insideX &&
            oldPos.z > gate.position.z && player.position.z <= gate.position.z)
        {
            player.position.z = gate.position.z + 0.01f;
        }
    }

    // If gate has an enclosure (blocker cube around gate), enforce it
    if (gate.enclosureActive)
    {
        float minX = gate.position.x - gate.enclosureHalfW;
        float maxX = gate.position.x + gate.enclosureHalfW;
        float minZ = gate.position.z - gate.enclosureHalfD;
        float maxZ = gate.position.z + gate.enclosureHalfD;

        if (player.position.x > minX && player.position.x < maxX &&
            player.position.z > minZ && player.position.z < maxZ)
        {
            // push player to nearest outside edge
            float dxMin = std::abs(player.position.x - minX);
            float dxMax = std::abs(maxX - player.position.x);
            float dzMin = std::abs(player.position.z - minZ);
            float dzMax = std::abs(maxZ - player.position.z);

            float best = dxMin;
            int which = 0; // 0=minX,1=maxX,2=minZ,3=maxZ
            if (dxMax < best)
            {
                best = dxMax;
                which = 1;
            }
            if (dzMin < best)
            {
                best = dzMin;
                which = 2;
            }
            if (dzMax < best)
            {
                best = dzMax;
                which = 3;
            }

            if (which == 0)
                player.position.x = minX - 0.01f;
            else if (which == 1)
                player.position.x = maxX + 0.01f;
            else if (which == 2)
                player.position.z = minZ - 0.01f;
            else
                player.position.z = maxZ + 0.01f;
        }
    }

    // --- Keys: rotation, hover-to-pickup, collision & collection animation ---
    const float keyPickupRadius = 1.6f;    // radius to start hover/pickup (must be > collision dist)
    const float keyCollisionRadius = 0.4f; // keys act as small rigid bodies (smaller so hover possible)
    const float hoverToPickup = 1.2f;      // seconds to hover before auto-pick

    bool usedInteract = false;
    for (int i = 0; i < KEY_COUNT; i++)
    {
        if (keys[i].collected)
            continue;

        keys[i].rotation += 90.0f * dt; // continuous spin

        // distance to player (horizontal)
        float kdx = player.position.x - keys[i].position.x;
        float kdz = player.position.z - keys[i].position.z;
        float dist2k = kdx * kdx + kdz * kdz;

        // If not yet picked, keys block the player (rigid body)
        if (!keys[i].picked)
        {
            float collisionDist = playerRadius + keyCollisionRadius;
            if (dist2k < collisionDist * collisionDist)
            {
                float angle = std::atan2(kdz, kdx);
                player.position.x = keys[i].position.x + std::cos(angle) * collisionDist;
                player.position.z = keys[i].position.z + std::sin(angle) * collisionDist;
            }

            // Hover proximity: accumulate hover time
            if (dist2k < keyPickupRadius * keyPickupRadius)
            {
                keys[i].hoverTime += dt;
                // visual pulse while hovering
                float tfrac = keys[i].hoverTime / hoverToPickup;
                if (tfrac > 1.0f)
                    tfrac = 1.0f;
                keys[i].scale = 1.0f + 0.5f * tfrac;

                // auto-pick after hovering long enough
                if (keys[i].hoverTime >= hoverToPickup)
                {
                    keys[i].picked = true;
                    keys[i].scale = 1.0f;
                    printf("Picked up key %d (hover)\n", i);
                    playKeyPickupSound();
                }
            }
            else
            {
                // reset hover visual if moved away
                keys[i].hoverTime = 0.0f;
                keys[i].scale = 1.0f;
            }
        }

        // Interact click can pick instantly if in range
        if (interactRequest && !keys[i].collected && !keys[i].picked && !usedInteract)
        {
            if (dist2k < keyPickupRadius * keyPickupRadius)
            {
                keys[i].picked = true;
                keys[i].scale = 1.0f;
                printf("Picked up key %d (interact)\n", i);
                playKeyPickupSound();
                usedInteract = true;
            }
        }

        // picked -> scale up animation then mark collected
        if (keys[i].picked)
        {
            keys[i].scale += 1.5f * dt;
            if (keys[i].scale >= 2.0f)
            {
                keys[i].collected = true;
                printf("Key %d collected (animation finished)\n", i);
            }
        }
    }
    if (usedInteract)
        interactRequest = false;

    // --- If all keys collected, start opening the gate ---
    bool allCollected = true;
    for (int i = 0; i < KEY_COUNT; i++)
    {
        if (!keys[i].collected)
        {
            allCollected = false;
            break;
        }
    }
    if (allCollected && !gate.opening)
    {
        gate.opening = true;
        printf("All keys collected! Gate opening...\n");
        playGateOpenSound();
    }

    // If enclosure is active and keys collected, raise it (visual + removal)
    if (gate.enclosureActive && allCollected)
    {
        gate.enclosureOffset += 2.5f * dt; // rise faster
        if (gate.enclosureOffset >= gate.enclosureHeight)
        {
            gate.enclosureActive = false; // fully gone
            gate.enclosureOffset = gate.enclosureHeight;
            printf("Gate enclosure removed\n");
        }
    }

    // --- Gate opening animation ---
    if (gate.opening && gate.openOffset < gate.height)
    {
        gate.openOffset += 2.0f * dt;
        if (gate.openOffset > gate.height)
            gate.openOffset = gate.height;
    }

    // --- Boulder movement ---
    boulder.position.z += boulder.direction.z * boulder.speed * dt;
    if (boulder.position.z > boulder.endZ)
    {
        boulder.position.z = boulder.startZ;
    }

    // --- Collision: player vs boulder ---
    float dx = player.position.x - boulder.position.x;
    float dz = player.position.z - boulder.position.z;
    float dist2 = dx * dx + dz * dz;

    const float playerRadiusBoulder = 1.0f;
    float collisionDist = playerRadiusBoulder + boulder.radius;

    if (dist2 < collisionDist * collisionDist)
    {
        resetPlayerLevel1AfterBoulder();
    }

    // --- Level switch: go to Level 2 after passing gate ---
    if (gateFullyOpen && player.position.z < gate.position.z - 1.0f)
    {
        printf("Entering the temple... Level 2!\n");
        currentLevel = LEVEL2_TEMPLE;
        player.position = {0.0f, 0.0f, 10.0f};
        player.direction = {0.0f, 0.0f, -1.0f};
    }
}

// -------------------- LEVEL 2 UPDATE --------------------

void updateLevel2(float dt)
{
    updatePlayer(dt);

    // --- Lava collision ---
    if (player.position.x > lavaPit.minX && player.position.x < lavaPit.maxX &&
        player.position.z > lavaPit.minZ && player.position.z < lavaPit.maxZ)
    {
        resetPlayerLevel2();
    }
    // --- Temple platform boundaries ---
    // Clamp player position to within temple floor
    if (player.position.x < -29.2f)
        player.position.x = -29.2f;
    if (player.position.x > 29.2f)
        player.position.x = 29.2f;
    if (player.position.z < -39.2f)
        player.position.z = -39.2f;
    if (player.position.z > 19.2f)
        player.position.z = 19.2f;

    // --- Moving wall traps ---
    for (int i = 0; i < MOVING_WALL_COUNT; ++i)
    {
        MovingWall &w = movingWalls[i];

        // Oscillate along X with sine
        float offset = std::sin(globalTime * w.speed) * w.amplitude;
        float cx = w.basePos.x + offset;
        float cz = w.basePos.z;

        float halfW = w.width * 0.5f;
        float halfD = w.depth * 0.5f;

        bool hitX = (player.position.x > cx - halfW - 0.5f &&
                     player.position.x < cx + halfW + 0.5f);
        bool hitZ = (player.position.z > cz - halfD - 0.5f &&
                     player.position.z < cz + halfD + 0.5f);

        if (hitX && hitZ)
        {
            resetPlayerLevel2();
        }
    }

    // --- Pressure plates (activate via left-click OR by standing on them) ---
    if (interactRequest)
    {
        bool usedInteract = false;
        for (int i = 0; i < PLATE_COUNT && !usedInteract; i++)
        {
            float dx = player.position.x - plates[i].position.x;
            float dz = player.position.z - plates[i].position.z;
            float dist2 = dx * dx + dz * dz;

            if (!plates[i].activated && dist2 < 1.2f)
            {
                plates[i].activated = true;
                printf("Activated plate %d (interact)\n", i);
                usedInteract = true;
            }
        }
        if (usedInteract)
        {
            interactRequest = false;
        }
    }

    // Auto-activate plates when player stands on them
    for (int i = 0; i < PLATE_COUNT; i++)
    {
        if (!plates[i].activated)
        {
            float dx = player.position.x - plates[i].position.x;
            float dz = player.position.z - plates[i].position.z;
            float dist2 = dx * dx + dz * dz;
            if (dist2 < 1.0f) // standing close enough
            {
                plates[i].activated = true;
                printf("Activated plate %d (auto)\n", i);
            }
        }
    }

    // sink animation for activated plates
    for (int i = 0; i < PLATE_COUNT; i++)
    {
        if (plates[i].activated && plates[i].pressAmount < 0.2f)
        {
            plates[i].pressAmount += 0.5f * dt; // sink slowly
            if (plates[i].pressAmount > 0.2f)
                plates[i].pressAmount = 0.2f;
        }
    }

    // --- Check if all plates activated: open inner door ---
    bool allPlates = true;
    for (int i = 0; i < PLATE_COUNT; i++)
    {
        if (!plates[i].activated)
        {
            allPlates = false;
            break;
        }
    }
    if (allPlates && !innerDoor.opening)
    {
        innerDoor.opening = true;
        printf("All plates active! Final door opening...\n");
        playFinalDoorOpenSound();
        // TODO: play door sound here if you add audio
    }

    // --- Door opening animation ---
    if (innerDoor.opening && innerDoor.openOffset < innerDoor.height)
    {
        innerDoor.openOffset += 2.0f * dt;
        if (innerDoor.openOffset > innerDoor.height)
            innerDoor.openOffset = innerDoor.height;
    }

    // --- Place keys on altars when player clicks near them (during door open) ---
    if (interactRequest && allPlates && innerDoor.opening)
    {
        bool usedInteract = false;
        for (int i = 0; i < ALTAR_SLOT_COUNT && !usedInteract; i++)
        {
            if (!altarSlots[i].hasKey)
            {
                float dx = player.position.x - altarSlots[i].position.x;
                float dz = player.position.z - altarSlots[i].position.z;
                float dist2 = dx * dx + dz * dz;
                if (dist2 < 2.0f) // pickup radius
                {
                    altarSlots[i].hasKey = true;
                    printf("Placed key on altar %d!\n", i);
                    usedInteract = true;
                }
            }
        }
        if (usedInteract)
        {
            interactRequest = false;
        }
    }

    // --- Check if all altars have keys ---
    bool allAltarsFilled = true;
    for (int i = 0; i < ALTAR_SLOT_COUNT; i++)
    {
        if (!altarSlots[i].hasKey)
        {
            allAltarsFilled = false;
            break;
        }
    }

    // --- Win condition: player passes through opened door OR all altars filled ---
    bool doorFullyOpen = (innerDoor.opening && innerDoor.openOffset >= innerDoor.height - 0.1f);
    if ((doorFullyOpen && player.position.z < innerDoor.position.z - 1.0f) || (allAltarsFilled && allPlates))
    {
        if (!gameWon)
        {
            printf("YOU WIN! Lost Temple Escape completed.\n");
        }
        gameWon = true; // triggers golden light & HUD message
    }
}

// -------------------- MAIN UPDATE --------------------

void update()
{
    int now = glutGet(GLUT_ELAPSED_TIME);
    float dt = (now - lastTimeMs) / 1000.0f;
    lastTimeMs = now;
    globalTime += dt;

    if (currentLevel == LEVEL1_JUNGLE)
        updateLevel1(dt);
    else
        updateLevel2(dt);

    glutPostRedisplay();
}

// -------------------- RENDERING HELPERS --------------------

void drawGround()
{
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, texGrass);
    glColor3f(1.0f, 1.0f, 1.0f);

    glBegin(GL_QUADS);
    glNormal3f(0, 1, 0);
    glTexCoord2f(0, 0);
    glVertex3f(-50, 0, -50);
    glTexCoord2f(5, 0);
    glVertex3f(50, 0, -50);
    glTexCoord2f(5, 5);
    glVertex3f(50, 0, 50);
    glTexCoord2f(0, 5);
    glVertex3f(-50, 0, 50);
    glEnd();

    glDisable(GL_TEXTURE_2D);
}

void drawGoldenKey()
{
    // Key shaft
    glPushMatrix();
    glScalef(0.3f, 0.1f, 0.6f);
    glutSolidCube(1.0f);
    glPopMatrix();

    // Key head (circular)
    glPushMatrix();
    glTranslatef(0.0f, 0.0f, 0.35f);
    glScalef(0.4f, 0.15f, 0.1f);
    glutSolidSphere(1.0f, 16, 16);
    glPopMatrix();

    // Key teeth (3 small cubes at the end)
    for (int t = 0; t < 3; t++)
    {
        glPushMatrix();
        glTranslatef(-0.15f + t * 0.15f, -0.08f, -0.32f);
        glScalef(0.08f, 0.08f, 0.06f);
        glutSolidCube(1.0f);
        glPopMatrix();
    }
}

void drawKeys()
{
    for (int i = 0; i < KEY_COUNT; i++)
    {
        if (keys[i].collected)
            continue;

        glPushMatrix();
        glTranslatef(keys[i].position.x, keys[i].position.y, keys[i].position.z);
        glRotatef(keys[i].rotation, 0, 1, 0);
        glRotatef(45.0f, 1, 0, 0);
        glRotatef(45.0f, 0, 1, 0);

        float s = keys[i].scale; // scale used for hover pulse and pickup animation
        glScalef(s, s, s);

        glColor3f(1.0f, 0.85f, 0.0f); // bright golden
        drawGoldenKey();
        glPopMatrix();
    }
}

void drawBoulder()
{
    glPushMatrix();
    glTranslatef(boulder.position.x, boulder.position.y, boulder.position.z);
    glColor3f(0.4f, 0.3f, 0.2f); // rock
    glutSolidSphere(boulder.radius, 24, 24);
    glPopMatrix();
}

void drawGate()
{
    // Draw enclosure (blocking cube) if active or rising
    if (gate.enclosureActive || gate.enclosureOffset > 0.0f)
    {
        glPushMatrix();
        float encY = gate.enclosureOffset + gate.enclosureHeight * 0.5f;
        glTranslatef(gate.position.x, encY, gate.position.z);
        glScalef(gate.enclosureHalfW * 2.0f, gate.enclosureHeight, gate.enclosureHalfD * 2.0f);
        glColor3f(0.45f, 0.4f, 0.38f);
        glutSolidCube(1.0f);
        glPopMatrix();
    }

    glPushMatrix();
    float yCenter = gate.height * 0.5f + gate.openOffset;
    glTranslatef(gate.position.x, yCenter, gate.position.z);
    glScalef(gate.width, gate.height, 1.5f); // slightly thicker
    glColor3f(0.5f, 0.5f, 0.5f);             // stone gray
    glutSolidCube(1.0);
    glPopMatrix();
}

// ---- Extra Level 1 environment: pillars + rocks ----

void drawAncientPillar(float height)
{
    // Weathered cylindrical pillar with capital and base
    glPushMatrix();
    glScalef(1.0f, height, 1.0f);

    // Main cylinder body
    GLUquadricObj *quad = gluNewQuadric();
    gluQuadricTexture(quad, GL_TRUE);
    gluCylinder(quad, 0.5f, 0.45f, 1.0f, 20, 8);
    glPopMatrix();

    // Pillar capital (top decoration)
    glPushMatrix();
    glTranslatef(0.0f, height, 0.0f);
    glScalef(0.7f, 0.3f, 0.7f);
    glutSolidCube(1.0f);
    glPopMatrix();

    // Pillar base (bottom decoration)
    glPushMatrix();
    glTranslatef(0.0f, -0.15f, 0.0f);
    glScalef(0.8f, 0.3f, 0.8f);
    glutSolidCube(1.0f);
    glPopMatrix();
}

void drawEgyptianPyramid(float baseSize, float height)
{
    // Egyptian pyramid with stepped design
    glPushMatrix();

    float steps = 5.0f;
    for (int i = 0; i < (int)steps; i++)
    {
        float currentSize = baseSize * (1.0f - (i / steps) * 0.8f);
        float currentHeight = height / steps;
        float yPos = (i + 0.5f) * currentHeight;

        glPushMatrix();
        glTranslatef(0.0f, yPos, 0.0f);
        glScalef(currentSize, currentHeight, currentSize);
        glutSolidCube(1.0f);
        glPopMatrix();
    }

    glPopMatrix();
}

void drawGreekColumn(float height)
{
    // Greek Doric column with grooves (fluting)
    glPushMatrix();

    // Main shaft
    GLUquadricObj *quad = gluNewQuadric();
    gluQuadricTexture(quad, GL_TRUE);
    glPushMatrix();
    glScalef(1.0f, height, 1.0f);
    gluCylinder(quad, 0.6f, 0.55f, 1.0f, 24, 12);
    glPopMatrix();

    // Abacus (square top of capital)
    glPushMatrix();
    glTranslatef(0.0f, height, 0.0f);
    glScalef(0.9f, 0.2f, 0.9f);
    glutSolidCube(1.0f);
    glPopMatrix();

    // Echinus (curved part of capital)
    glPushMatrix();
    glTranslatef(0.0f, height - 0.1f, 0.0f);
    glScalef(0.75f, 0.15f, 0.75f);
    glutSolidSphere(1.0f, 16, 16);
    glPopMatrix();

    // Stylobate base (platform)
    glPushMatrix();
    glTranslatef(0.0f, -0.25f, 0.0f);
    glScalef(0.95f, 0.15f, 0.95f);
    glutSolidCube(1.0f);
    glPopMatrix();

    glPopMatrix();
}

void drawAztecTemple()
{
    // Aztec pyramid temple with stepped design and decorative elements
    glPushMatrix();

    // Base platform (larger)
    glPushMatrix();
    glScalef(3.5f, 0.4f, 3.5f);
    glutSolidCube(1.0f);
    glPopMatrix();

    // First step
    glPushMatrix();
    glTranslatef(0.0f, 0.4f, 0.0f);
    glScalef(2.8f, 0.5f, 2.8f);
    glutSolidCube(1.0f);
    glPopMatrix();

    // Second step
    glPushMatrix();
    glTranslatef(0.0f, 0.9f, 0.0f);
    glScalef(2.1f, 0.5f, 2.1f);
    glutSolidCube(1.0f);
    glPopMatrix();

    // Third step
    glPushMatrix();
    glTranslatef(0.0f, 1.4f, 0.0f);
    glScalef(1.4f, 0.5f, 1.4f);
    glutSolidCube(1.0f);
    glPopMatrix();

    // Top pyramid cap
    glPushMatrix();
    glTranslatef(0.0f, 1.9f, 0.0f);
    glScalef(0.8f, 0.7f, 0.8f);
    glutSolidCube(1.0f);
    glPopMatrix();

    // Decorative spire on top
    glPushMatrix();
    glTranslatef(0.0f, 2.8f, 0.0f);
    glScalef(0.4f, 0.6f, 0.4f);
    glutSolidCone(1.0f, 1.0f, 12, 6);
    glPopMatrix();

    glPopMatrix();
}

void drawJungleRocksAndPillars()
{
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, texStone);
    glColor3f(0.8f, 0.75f, 0.6f); // weathered stone

    float templeX = gate.position.x;
    float templeZ = gate.position.z;

    // --- CENTRAL AZTEC PYRAMID TEMPLE (Textured) ---
    glPushMatrix();
    glTranslatef(templeX, 0.0f, templeZ - 5.0f);
    glColor3f(0.75f, 0.7f, 0.55f);

    // Base platform (larger)
    glPushMatrix();
    glScalef(3.5f, 0.4f, 3.5f);
    glutSolidCube(1.0f);
    glPopMatrix();

    // First step
    glColor3f(0.8f, 0.75f, 0.6f);
    glPushMatrix();
    glTranslatef(0.0f, 0.4f, 0.0f);
    glScalef(2.8f, 0.5f, 2.8f);
    glutSolidCube(1.0f);
    glPopMatrix();

    // Second step
    glColor3f(0.85f, 0.8f, 0.65f);
    glPushMatrix();
    glTranslatef(0.0f, 0.9f, 0.0f);
    glScalef(2.1f, 0.5f, 2.1f);
    glutSolidCube(1.0f);
    glPopMatrix();

    // Third step
    glColor3f(0.8f, 0.75f, 0.6f);
    glPushMatrix();
    glTranslatef(0.0f, 1.4f, 0.0f);
    glScalef(1.4f, 0.5f, 1.4f);
    glutSolidCube(1.0f);
    glPopMatrix();

    // Top pyramid cap
    glColor3f(0.9f, 0.85f, 0.7f);
    glPushMatrix();
    glTranslatef(0.0f, 1.9f, 0.0f);
    glScalef(0.8f, 0.7f, 0.8f);
    glutSolidCube(1.0f);
    glPopMatrix();

    // Decorative spire on top
    glColor3f(0.7f, 0.65f, 0.5f);
    glPushMatrix();
    glTranslatef(0.0f, 2.8f, 0.0f);
    glScalef(0.4f, 0.6f, 0.4f);
    glutSolidCone(1.0f, 1.0f, 12, 6);
    glPopMatrix();

    glPopMatrix();

    // --- GREEK COLONNADE (Left side) - Textured ---
    glColor3f(0.85f, 0.8f, 0.65f);
    float columnHeight = 16.5f;
    for (int i = 0; i < 4; i++)
    {
        glPushMatrix();
        glTranslatef(templeX - 8.0f, 0.0f, templeZ - 12.0f + i * 3.0f);

        // Main shaft
        GLUquadricObj *quad = gluNewQuadric();
        gluQuadricTexture(quad, GL_TRUE);
        glPushMatrix();
        glScalef(1.0f, columnHeight, 1.0f);
        gluCylinder(quad, 0.6f, 0.55f, 1.0f, 24, 12);
        glPopMatrix();

        // Abacus (square top of capital)
        glColor3f(0.8f, 0.75f, 0.6f);
        glPushMatrix();
        glTranslatef(0.0f, columnHeight, 0.0f);
        glScalef(0.9f, 0.3f, 0.9f);
        glutSolidCube(1.0f);
        glPopMatrix();

        // Echinus (curved part of capital)
        glColor3f(0.9f, 0.85f, 0.7f);
        glPushMatrix();
        glTranslatef(0.0f, columnHeight - 0.1f, 0.0f);
        glScalef(0.75f, 0.15f, 0.75f);
        glutSolidSphere(1.0f, 16, 16);
        glPopMatrix();

        // Stylobate base (platform)
        glColor3f(0.75f, 0.7f, 0.55f);
        glPushMatrix();
        glTranslatef(0.0f, -0.25f, 0.0f);
        glScalef(0.95f, 0.15f, 0.95f);
        glutSolidCube(1.0f);
        glPopMatrix();

        glPopMatrix();
    }

    // --- GREEK COLONNADE (Right side) - Textured ---
    glColor3f(0.85f, 0.8f, 0.65f);
    float columnHeightRight = 16.5f;
    for (int i = 0; i < 4; i++)
    {
        glPushMatrix();
        glTranslatef(templeX + 8.0f, 0.0f, templeZ - 12.0f + i * 3.0f);

        // Main shaft
        GLUquadricObj *quad = gluNewQuadric();
        gluQuadricTexture(quad, GL_TRUE);
        glPushMatrix();
        glScalef(1.0f, columnHeightRight, 1.0f);
        gluCylinder(quad, 0.6f, 0.55f, 1.0f, 24, 12);
        glPopMatrix();

        // Abacus (square top of capital)
        glColor3f(0.8f, 0.75f, 0.6f);
        glPushMatrix();
        glTranslatef(0.0f, columnHeightRight, 0.0f);
        glScalef(0.9f, 0.3f, 0.9f);
        glutSolidCube(1.0f);
        glPopMatrix();

        // Echinus (curved part of capital)
        glColor3f(0.9f, 0.85f, 0.7f);
        glPushMatrix();
        glTranslatef(0.0f, columnHeightRight - 0.1f, 0.0f);
        glScalef(0.75f, 0.2f, 0.75f);
        glutSolidSphere(1.0f, 16, 16);
        glPopMatrix();

        // Stylobate base (platform)
        glColor3f(0.75f, 0.7f, 0.55f);
        glPushMatrix();
        glTranslatef(0.0f, -0.25f, 0.0f);
        glScalef(0.95f, 0.15f, 0.95f);
        glutSolidCube(1.0f);
        glPopMatrix();

        glPopMatrix();
    }

    // --- EGYPTIAN OBELISKS (front) - Textured ---
    glColor3f(0.8f, 0.75f, 0.6f);
    glPushMatrix();
    glTranslatef(templeX - 5.0f, 0.0f, templeZ + 3.0f);
    glScalef(0.6f, 1.0f, 0.6f);
    glutSolidCone(1.0f, 4.0f, 16, 8);
    glPopMatrix();

    glColor3f(0.85f, 0.8f, 0.65f);
    glPushMatrix();
    glTranslatef(templeX + 5.0f, 0.0f, templeZ + 3.0f);
    glScalef(0.6f, 1.0f, 0.6f);
    glutSolidCone(1.0f, 4.0f, 16, 8);
    glPopMatrix();

    // --- ANCIENT PILLARED GATEWAY (Egyptian style) - Textured ---
    glColor3f(0.8f, 0.75f, 0.6f);
    float gatewayColumnHeight = 13.0f;
    for (int side = -1; side <= 1; side += 2)
    {
        glPushMatrix();
        glTranslatef(templeX + side * 4.0f, 0.0f, templeZ - 25.0f);

        // Main shaft
        GLUquadricObj *quad = gluNewQuadric();
        gluQuadricTexture(quad, GL_TRUE);
        glPushMatrix();
        glScalef(1.0f, gatewayColumnHeight, 1.0f);
        gluCylinder(quad, 0.6f, 0.55f, 1.0f, 24, 12);
        glPopMatrix();

        // Abacus
        glColor3f(0.75f, 0.7f, 0.55f);
        glPushMatrix();
        glTranslatef(0.0f, gatewayColumnHeight, 0.0f);
        glScalef(0.9f, 0.3f, 0.9f);
        glutSolidCube(1.0f);
        glPopMatrix();

        // Echinus
        glColor3f(0.85f, 0.8f, 0.65f);
        glPushMatrix();
        glTranslatef(0.0f, gatewayColumnHeight - 0.1f, 0.0f);
        glScalef(0.75f, 0.2f, 0.75f);
        glutSolidSphere(1.0f, 16, 16);
        glPopMatrix();

        // Base
        glColor3f(0.7f, 0.65f, 0.5f);
        glPushMatrix();
        glTranslatef(0.0f, -0.25f, 0.0f);
        glScalef(0.95f, 0.15f, 0.95f);
        glutSolidCube(1.0f);
        glPopMatrix();

        glPopMatrix();
    }

    // Gateway lintel - Textured
    glColor3f(0.75f, 0.7f, 0.55f);
    glPushMatrix();
    glTranslatef(templeX, 13.5f, templeZ - 25.0f);
    glScalef(8.5f, 0.4f, 1.0f);
    glutSolidCube(1.0f);
    glPopMatrix();

    glDisable(GL_TEXTURE_2D);

    // --- SCATTERED ANCIENT STONES & RUINS (Textured) ---
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, texStone);

    float ruinPositions[15][3] = {
        {-18.0f, 0.6f, -8.0f}, {-10.0f, 0.5f, -15.0f}, {8.0f, 0.7f, -12.0f}, {-22.0f, 0.8f, 5.0f}, {15.0f, 0.55f, 8.0f}, {-5.0f, 0.45f, 10.0f}, {20.0f, 0.65f, -5.0f}, {-15.0f, 0.5f, 20.0f}, {12.0f, 0.6f, -22.0f}, {-8.0f, 0.55f, -28.0f}, {25.0f, 0.7f, 2.0f}, {-28.0f, 0.6f, -10.0f}, {18.0f, 0.48f, 15.0f}, {-20.0f, 0.65f, -20.0f}, {5.0f, 0.5f, -30.0f}};

    for (int i = 0; i < 15; i++)
    {
        float size = 0.5f + (i % 4) * 0.25f;
        float darkness = 0.3f + (i * 0.03f);
        glColor3f(darkness + 0.15f, darkness + 0.1f, darkness);
        glPushMatrix();
        glTranslatef(ruinPositions[i][0], ruinPositions[i][1], ruinPositions[i][2]);
        glutSolidSphere(size, 14, 14);
        glPopMatrix();
    }

    glDisable(GL_TEXTURE_2D);
}

// ---- Unstable wooden rope bridge ----

void drawBridge()
{
    glPushMatrix();
    glTranslatef(bridge.center.x, bridge.center.y, bridge.center.z);

    // Tilt around X as it collapses
    glRotatef(-bridge.fallProgress, 1, 0, 0);

    glColor3f(0.55f, 0.27f, 0.07f); // wood color

    int plankCount = 6;
    float plankSpacing = bridge.length / plankCount;

    for (int i = 0; i < plankCount; ++i)
    {
        glPushMatrix();
        float zOffset = -bridge.length / 2.0f + plankSpacing * (i + 0.5f);
        glTranslatef(0.0f, 0.0f, zOffset);
        glScalef(bridge.width, 0.2f, plankSpacing * 0.9f);
        glutSolidCube(1.0f);
        glPopMatrix();
    }

    glPopMatrix();
}

// ---- Level 2 drawing ----

void drawTempleFloor()
{
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, texStone);
    glColor3f(1.0f, 1.0f, 1.0f);

    glBegin(GL_QUADS);
    glNormal3f(0, 1, 0);
    glTexCoord2f(0, 0);
    glVertex3f(-30, 0, -40);
    glTexCoord2f(4, 0);
    glVertex3f(30, 0, -40);
    glTexCoord2f(4, 4);
    glVertex3f(30, 0, 20);
    glTexCoord2f(0, 4);
    glVertex3f(-30, 0, 20);
    glEnd();

    glDisable(GL_TEXTURE_2D);
}

void drawLavaPit()
{
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, texLava);
    glColor3f(1.0f, 1.0f, 1.0f);

    float scroll = globalTime * 0.2f;

    glBegin(GL_QUADS);
    glNormal3f(0, 1, 0);
    glTexCoord2f(0.0f + scroll, 0.0f);
    glVertex3f(lavaPit.minX, 0.01f, lavaPit.minZ);

    glTexCoord2f(2.0f + scroll, 0.0f);
    glVertex3f(lavaPit.maxX, 0.01f, lavaPit.minZ);

    glTexCoord2f(2.0f + scroll, 2.0f);
    glVertex3f(lavaPit.maxX, 0.01f, lavaPit.maxZ);

    glTexCoord2f(0.0f + scroll, 2.0f);
    glVertex3f(lavaPit.minX, 0.01f, lavaPit.maxZ);
    glEnd();

    glDisable(GL_TEXTURE_2D);
}

void drawPlates()
{
    for (int i = 0; i < PLATE_COUNT; i++)
    {
        glPushMatrix();
        float y = 0.2f - plates[i].pressAmount;
        glTranslatef(plates[i].position.x, y, plates[i].position.z);
        glScalef(1.0f, 0.2f, 1.0f);
        glColor3f(0.8f, 0.7f, 0.3f); // golden-ish
        glutSolidCube(1.0);
        glPopMatrix();
    }
}

void drawInnerDoor()
{
    glPushMatrix();
    float yCenter = innerDoor.height * 0.5f + innerDoor.openOffset;
    glTranslatef(innerDoor.position.x, yCenter, innerDoor.position.z);
    glScalef(innerDoor.width, innerDoor.height, 1.5f);
    glColor3f(0.4f, 0.4f, 0.45f);
    glutSolidCube(1.0);
    glPopMatrix();
}

// ---- Temple walls (back + left + right) ----

void drawTempleWalls()
{
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, texStone);
    glColor3f(1.0f, 1.0f, 1.0f);

    float h = 6.0f;

    glBegin(GL_QUADS);
    // Back wall (at z = -40, facing +z)
    glNormal3f(0, 0, 1);
    glTexCoord2f(0, 0);
    glVertex3f(-30, 0, -40);
    glTexCoord2f(4, 0);
    glVertex3f(30, 0, -40);
    glTexCoord2f(4, 2);
    glVertex3f(30, h, -40);
    glTexCoord2f(0, 2);
    glVertex3f(-30, h, -40);
    // Left wall (x = -30, facing +x)
    glNormal3f(1, 0, 0);
    glTexCoord2f(0, 0);
    glVertex3f(-30, 0, 20);
    glTexCoord2f(4, 0);
    glVertex3f(-30, 0, -40);
    glTexCoord2f(4, 2);
    glVertex3f(-30, h, -40);
    glTexCoord2f(0, 2);
    glVertex3f(-30, h, 20);
    // Right wall (x = 30, facing -x)
    glNormal3f(-1, 0, 0);
    glTexCoord2f(0, 0);
    glVertex3f(30, 0, -40);
    glTexCoord2f(4, 0);
    glVertex3f(30, 0, 20);
    glTexCoord2f(4, 2);
    glVertex3f(30, h, 20);
    glTexCoord2f(0, 2);
    glVertex3f(30, h, -40);
    glEnd();

    glDisable(GL_TEXTURE_2D);
}

// ---- Torches geometry ----

void drawTorches()
{
    for (int i = 0; i < TORCH_COUNT; ++i)
    {
        const Torch &t = torches[i];

        // Wooden pole
        glPushMatrix();
        glTranslatef(t.position.x, t.position.y + t.height * 0.5f, t.position.z);
        glScalef(0.2f, t.height, 0.2f);
        glColor3f(0.4f, 0.2f, 0.05f);
        glutSolidCube(1.0f);
        glPopMatrix();

        // Stone base
        glPushMatrix();
        glTranslatef(t.position.x, t.position.y + 0.25f, t.position.z);
        glScalef(0.8f, 0.5f, 0.8f);
        glColor3f(0.5f, 0.5f, 0.5f);
        glutSolidCube(1.0f);
        glPopMatrix();

        // Flame (slightly animated flicker scale)
        float flickerScale = 1.0f + 0.1f * std::sin(globalTime * 10.0f + i);
        glPushMatrix();
        glTranslatef(t.position.x, t.position.y + t.height + 0.3f, t.position.z);
        glScalef(flickerScale, flickerScale, flickerScale);
        glColor3f(1.0f, 0.5f, 0.1f);
        glutSolidSphere(0.3, 14, 14);
        glPopMatrix();

        // Rotating torchlight cone (visual light beam)
        glPushMatrix();
        glTranslatef(t.position.x, t.position.y + t.height + 0.3f, t.position.z);
        glRotatef(globalTime * 50.0f + i * 30.0f, 0, 1, 0);
        glRotatef(-90.0f, 1, 0, 0); // cone pointing downwards
        glColor3f(1.0f, 0.8f, 0.3f);
        glutSolidCone(0.7f, 1.5f, 16, 4);
        glPopMatrix();
    }
}

// ---- Altar slots with glow ----

void drawAltars()
{
    bool allKeysPlaced = true;
    for (int i = 0; i < KEY_COUNT; ++i)
    {
        if (!keys[i].collected)
        {
            allKeysPlaced = false;
            break;
        }
    }

    for (int i = 0; i < ALTAR_SLOT_COUNT; ++i)
    {
        const AltarSlot &a = altarSlots[i];

        // Stone pedestal
        glPushMatrix();
        glTranslatef(a.position.x, 0.3f, a.position.z);
        glScalef(0.8f, 0.6f, 0.8f);
        glColor3f(0.5f, 0.5f, 0.5f);
        glutSolidCube(1.0f);
        glPopMatrix();

        // Glowing orb when all keys placed
        if (allKeysPlaced)
        {
            float glowScale = 0.5f + 0.1f * std::sin(globalTime * 4.0f + i);
            glPushMatrix();
            glTranslatef(a.position.x, 0.9f, a.position.z);
            glScalef(glowScale, glowScale, glowScale);
            glColor3f(1.0f, 0.9f, 0.3f);
            glutSolidSphere(0.4f, 16, 16);
            glPopMatrix();
        }
    }
}

// ---- Moving wall traps drawing ----

void drawMovingWalls()
{
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, texStone);
    glColor3f(1.0f, 1.0f, 1.0f);

    for (int i = 0; i < MOVING_WALL_COUNT; ++i)
    {
        const MovingWall &w = movingWalls[i];
        float offset = std::sin(globalTime * w.speed) * w.amplitude;
        float cx = w.basePos.x + offset;
        float cy = w.basePos.y + w.height * 0.5f;
        float cz = w.basePos.z;

        glPushMatrix();
        glTranslatef(cx, cy, cz);
        glScalef(w.width, w.height, w.depth);
        glutSolidCube(1.0f);
        glPopMatrix();
    }

    glDisable(GL_TEXTURE_2D);
}

// ---- Level wrappers ----

void drawLevel1()
{
    drawGround();
    drawJungleRocksAndPillars();
    drawBridge();
    drawKeys();
    drawBoulder();
    drawGate();
}

void drawLevel2()
{
    drawTempleFloor();
    drawLavaPit();
    drawPlates();
    drawInnerDoor();
    drawTempleWalls();
    drawTorches();
    drawAltars();
    drawMovingWalls();
}

// -------------------- LIGHTING --------------------

void setupLights()
{
    glEnable(GL_LIGHTING);

    // Common material setup
    glEnable(GL_COLOR_MATERIAL);
    glColorMaterial(GL_FRONT_AND_BACK, GL_AMBIENT_AND_DIFFUSE);
    glEnable(GL_NORMALIZE);

    // Light 0: main light (sun in L1, ambient in L2)
    GLfloat ambient0[] = {0.2f, 0.2f, 0.2f, 1.0f};
    GLfloat diffuse0[] = {0.9f, 0.9f, 0.8f, 1.0f};

    // Light 1: animated torch/secondary light
    GLfloat ambient1[] = {0.0f, 0.0f, 0.0f, 1.0f};
    GLfloat diffuse1[] = {1.0f, 0.5f, 0.2f, 1.0f};

    glEnable(GL_LIGHT0);
    glEnable(GL_LIGHT1);

    if (currentLevel == LEVEL1_JUNGLE)
    {
        // Moving directional sun in Level 1
        float intensity = 0.7f + 0.2f * std::sin(globalTime * 0.5f);
        diffuse0[0] = 0.9f * intensity;
        diffuse0[1] = 0.9f * intensity;
        diffuse0[2] = 0.8f * intensity;

        float theta = globalTime * 0.1f; // slow rotation
        GLfloat sunDir[] = {
            0.3f * std::cos(theta),
            -1.0f,
            0.2f * std::sin(theta),
            0.0f}; // directional

        glLightfv(GL_LIGHT0, GL_POSITION, sunDir);
        glLightfv(GL_LIGHT0, GL_AMBIENT, ambient0);
        glLightfv(GL_LIGHT0, GL_DIFFUSE, diffuse0);

        // Soft fill from the front (like a bounce light)
        GLfloat pos1[] = {0.0f, 10.0f, 10.0f, 1.0f};
        diffuse1[0] = 0.3f;
        diffuse1[1] = 0.3f;
        diffuse1[2] = 0.4f;
        glLightfv(GL_LIGHT1, GL_POSITION, pos1);
        glLightfv(GL_LIGHT1, GL_AMBIENT, ambient1);
        glLightfv(GL_LIGHT1, GL_DIFFUSE, diffuse1);
    }
    else
    {
        // Level 2: interior temple lighting
        GLfloat pos0[] = {0.0f, 10.0f, 0.0f, 1.0f}; // dim overhead ambient
        diffuse0[0] = 0.4f;
        diffuse0[1] = 0.4f;
        diffuse0[2] = 0.5f;
        glLightfv(GL_LIGHT0, GL_POSITION, pos0);
        glLightfv(GL_LIGHT0, GL_AMBIENT, ambient0);
        glLightfv(GL_LIGHT0, GL_DIFFUSE, diffuse0);

        if (!gameWon)
        {
            // Torch over central lava
            GLfloat pos1[] = {0.0f, 3.0f, -3.0f, 1.0f};
            float flicker = 0.7f + 0.3f * std::sin(globalTime * 10.0f);
            diffuse1[0] = 1.0f * flicker;
            diffuse1[1] = 0.5f * flicker;
            diffuse1[2] = 0.2f * flicker;

            glLightfv(GL_LIGHT1, GL_POSITION, pos1);
            glLightfv(GL_LIGHT1, GL_AMBIENT, ambient1);
            glLightfv(GL_LIGHT1, GL_DIFFUSE, diffuse1);
        }
        else
        {
            // GAME WON: golden light shining from the door
            GLfloat pos1[] = {
                innerDoor.position.x,
                innerDoor.height + 3.0f,
                innerDoor.position.z + 3.0f,
                1.0f};

            diffuse1[0] = 1.0f;
            diffuse1[1] = 0.9f;
            diffuse1[2] = 0.4f;
            ambient1[0] = 0.3f;
            ambient1[1] = 0.3f;
            ambient1[2] = 0.2f;

            glLightfv(GL_LIGHT1, GL_POSITION, pos1);
            glLightfv(GL_LIGHT1, GL_AMBIENT, ambient1);
            glLightfv(GL_LIGHT1, GL_DIFFUSE, diffuse1);
        }
    }
}

// -------------------- HUD (2D text) --------------------

void renderBitmapString(float x, float y, void *font, const char *string)
{
    glRasterPos2f(x, y);
    for (const char *c = string; *c != '\0'; c++)
    {
        glutBitmapCharacter(font, *c);
    }
}

void drawHUD()
{
    // Switch to 2D orthographic
    glMatrixMode(GL_PROJECTION);
    glPushMatrix();
    glLoadIdentity();
    gluOrtho2D(0, 1, 0, 1);

    glMatrixMode(GL_MODELVIEW);
    glPushMatrix();
    glLoadIdentity();

    glDisable(GL_LIGHTING);
    glDisable(GL_DEPTH_TEST);

    char bufLevel[64];
    if (currentLevel == LEVEL1_JUNGLE)
        std::snprintf(bufLevel, sizeof(bufLevel), "Level 1 - Jungle Ruins");
    else
        std::snprintf(bufLevel, sizeof(bufLevel), "Level 2 - Temple Interior");

    int collectedCount = 0;
    for (int i = 0; i < KEY_COUNT; i++)
        if (keys[i].collected)
            collectedCount++;

    char bufKeys[64];
    std::snprintf(bufKeys, sizeof(bufKeys), "Keys: %d / %d", collectedCount, KEY_COUNT);

    glColor3f(1, 1, 1);
    renderBitmapString(0.02f, 0.95f, GLUT_BITMAP_HELVETICA_18, bufLevel);
    renderBitmapString(0.02f, 0.90f, GLUT_BITMAP_HELVETICA_18, bufKeys);

    if (currentLevel == LEVEL1_JUNGLE)
    {
        renderBitmapString(0.02f, 0.05f, GLUT_BITMAP_HELVETICA_12,
                           "WASD: move | Space: jump | Shift: sprint | Right-click: camera | P: interact | R: respawn");
    }
    else
    {
        if (!gameWon)
        {
            bool allPlates = true;
            for (int i = 0; i < PLATE_COUNT; i++)
                if (!plates[i].activated)
                    allPlates = false;
            if (allPlates && innerDoor.opening && collectedCount < KEY_COUNT)
                renderBitmapString(0.02f, 0.05f, GLUT_BITMAP_HELVETICA_12,
                                   "Place the keys on the glowing altars!");
            else
                renderBitmapString(0.02f, 0.05f, GLUT_BITMAP_HELVETICA_12,
                                   "Avoid lava & moving walls, press P on plates, reach the final door!");
        }
        else
        {
            renderBitmapString(0.02f, 0.05f, GLUT_BITMAP_HELVETICA_12,
                               "You escaped the lost temple! Explore the chamber or press R to restart.");
        }
    }

    glEnable(GL_DEPTH_TEST);

    // Restore matrices
    glMatrixMode(GL_MODELVIEW);
    glPopMatrix();

    glMatrixMode(GL_PROJECTION);
    glPopMatrix();
    glMatrixMode(GL_MODELVIEW);

    glEnable(GL_LIGHTING);
}

// -------------------- RENDER SCENE --------------------

void renderScene()
{
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    glLoadIdentity();
    setCamera();

    setupLights();

    if (currentLevel == LEVEL1_JUNGLE)
        drawLevel1();
    else
        drawLevel2();

    // Draw player cube (third person only: in first person the camera is inside it)
    if (currentCamera == THIRD_PERSON)
    {
        glPushMatrix();
        glTranslatef(player.position.x, player.position.y + 1.0f, player.position.z);
        glColor3f(1.0f, 0.8f, 0.2f);
        glutSolidCube(1.0);
        glPopMatrix();
    }

    drawHUD();

    glutSwapBuffers();
}

// -------------------- INPUT HANDLERS --------------------

// Detect SHIFT using GLUT modifiers
void updateShiftState()
{
    int mods = glutGetModifiers();
    keyShift = (mods & GLUT_ACTIVE_SHIFT);
}

void keyboardDown(unsigned char key, int x, int y)
{
    switch (key)
    {
    case 'w':
    case 'W':
        keyW = true;
        break;
    case 'a':
    case 'A':
        keyA = true;
        break;
    case 's':
    case 'S':
        keyS = true;
        break;
    case 'd':
    case 'D':
        keyD = true;
        break;

    case ' ': // Spacebar jump
        if (player.onGround)
        {
            player.verticalVelocity = 6.0f; // jump impulse
            player.onGround = false;
        }
        break;

    case 'p':
    case 'P': // interact with objects
        interactRequest = true;
        break;

    case 'r':
    case 'R': // quick reset
        if (currentLevel == LEVEL1_JUNGLE)
        {
            resetPlayerLevel1AfterBoulder();
        }
        else
        {
            resetPlayerLevel2();
        }
        gameWon = false;
        break;

    case 27: // ESC
        std::exit(0);
    }

    updateShiftState();
}

void keyboardUp(unsigned char key, int x, int y)
{
    switch (key)
    {
    case 'w':
    case 'W':
        keyW = false;
        break;
    case 'a':
    case 'A':
        keyA = false;
        break;
    case 's':
    case 'S':
        keyS = false;
        break;
    case 'd':
    case 'D':
        keyD = false;
        break;
    }

    updateShiftState();
}

// Mouse: right click toggles camera, left click = interact, movement rotates view
int lastMouseX = -1, lastMouseY = -1;

void mouseButton(int button, int state, int x, int y)
{
    if (button == GLUT_RIGHT_BUTTON && state == GLUT_DOWN)
    {
        currentCamera = (currentCamera == FIRST_PERSON) ? THIRD_PERSON : FIRST_PERSON;
    }
    lastMouseX = x;
    lastMouseY = y;
}

void mouseMotion(int x, int y)
{
    if (lastMouseX < 0 || lastMouseY < 0)
    {
        lastMouseX = x;
        lastMouseY = y;
        return;
    }

    float dx = (x - lastMouseX) * 0.005f;
    float dy = (y - lastMouseY) * 0.005f;
    lastMouseX = x;
    lastMouseY = y;

    float cosA = std::cos(dx);
    float sinA = std::sin(dx);
    Vec3 dir = player.direction;
    Vec3 newDir;
    newDir.x = dir.x * cosA - dir.z * sinA;
    newDir.z = dir.x * sinA + dir.z * cosA;
    newDir.y = dir.y;

    newDir.y += -dy;
    float len = std::sqrt(newDir.x * newDir.x + newDir.y * newDir.y + newDir.z * newDir.z);
    if (len > 0.0001f)
    {
        newDir.x /= len;
        newDir.y /= len;
        newDir.z /= len;
    }

    player.direction = newDir;
}

// -------------------- INIT & MAIN --------------------

void init()
{
    glEnable(GL_DEPTH_TEST);
    glClearColor(0.5f, 0.8f, 1.0f, 1.0f); // sky color

    player.position = {0.0f, 0.0f, 5.0f};
    player.direction = {0.0f, 0.0f, -1.0f};
    player.speed = 5.0f;
    player.onGround = true;
    player.verticalVelocity = 0.0f;

    lastTimeMs = glutGet(GLUT_ELAPSED_TIME);
    globalTime = 0.0f;
    gameWon = false;
    interactRequest = false;

    // Level 1 keys
    for (int i = 0; i < KEY_COUNT; i++)
    {
        keys[i].position = {-10 + i * 5.0f, 1.0f, -20 + i * 3.0f};
        keys[i].collected = false;
        keys[i].picked = false;
        keys[i].rotation = 0.0f;
        keys[i].scale = 1.0f;
        keys[i].hoverTime = 0.0f;
    }

    // Boulder
    boulder.position = {0.0f, 1.0f, -40.0f};
    boulder.radius = 1.5f;
    boulder.direction = {0.0f, 0.0f, 1.0f};
    boulder.speed = 15.0f;
    boulder.startZ = -40.0f;
    boulder.endZ = 10.0f;

    // Gate
    gate.position = {0.0f, 0.0f, -30.0f};
    gate.width = 6.0f;
    gate.height = 5.0f;
    gate.opening = false;
    gate.openOffset = 0.0f;
    // enclosure: block access to gate until keys are collected
    gate.enclosureActive = true;
    gate.enclosureHalfW = 5.0f;
    gate.enclosureHalfD = 4.0f;
    gate.enclosureHeight = 4.0f;
    gate.enclosureOffset = 0.0f;

    // Unstable bridge in front of you in jungle
    bridge.center = {0.0f, 0.1f, -15.0f};
    bridge.length = 8.0f;
    bridge.width = 2.0f;
    bridge.broken = false;
    bridge.fallProgress = 0.0f;

    // Level 2 objects
    // Lava pit in the center
    lavaPit.minX = -2.0f;
    lavaPit.maxX = 2.0f;
    lavaPit.minZ = -5.0f;
    lavaPit.maxZ = -1.0f;

    // Plates behind lava
    plates[0].position = {-4.0f, 0.0f, -10.0f};
    plates[1].position = {0.0f, 0.0f, -10.0f};
    plates[2].position = {4.0f, 0.0f, -10.0f};
    for (int i = 0; i < PLATE_COUNT; i++)
    {
        plates[i].activated = false;
        plates[i].pressAmount = 0.0f;
    }

    // Inner door at back of temple
    innerDoor.position = {0.0f, 0.0f, -20.0f};
    innerDoor.width = 6.0f;
    innerDoor.height = 5.0f;
    innerDoor.opening = false;
    innerDoor.openOffset = 0.0f;

    // Torches: one near lava, two near final door
    torches[0].position = {0.0f, 0.0f, -3.0f};
    torches[0].height = 2.5f;

    torches[1].position = {-5.0f, 0.0f, -18.0f};
    torches[1].height = 2.5f;

    torches[2].position = {5.0f, 0.0f, -18.0f};
    torches[2].height = 2.5f;

    // Altar slots in front of inner door
    float startX = -4.0f;
    float stepX = 2.0f;
    for (int i = 0; i < ALTAR_SLOT_COUNT; ++i)
    {
        altarSlots[i].position = {startX + i * stepX, 0.0f, innerDoor.position.z + 3.0f};
        altarSlots[i].hasKey = false;
    }

    // Moving wall traps
    movingWalls[0].basePos = {-1.5f, 1.0f, -7.0f};
    movingWalls[0].width = 3.0f;
    movingWalls[0].height = 3.0f;
    movingWalls[0].depth = 1.0f;
    movingWalls[0].amplitude = 1.5f;
    movingWalls[0].speed = 1.5f;

    movingWalls[1].basePos = {1.5f, 1.0f, -13.0f};
    movingWalls[1].width = 3.0f;
    movingWalls[1].height = 3.0f;
    movingWalls[1].depth = 1.0f;
    movingWalls[1].amplitude = 1.8f;
    movingWalls[1].speed = 1.2f;

    // Textures
    glEnable(GL_TEXTURE_2D);
    initTextures();
    glDisable(GL_TEXTURE_2D);

    // Lighting is set up per-frame in setupLights()
}

void reshape(int w, int h)
{
    if (h == 0)
        h = 1;
    float aspect = (float)w / (float)h;

    glViewport(0, 0, w, h);
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    gluPerspective(60.0, aspect, 0.1, 200.0);

    glMatrixMode(GL_MODELVIEW);
}

int main(int argc, char **argv)
{
    glutInit(&argc, argv);
    glutInitDisplayMode(GLUT_DOUBLE | GLUT_RGB | GLUT_DEPTH);
    glutInitWindowSize(1280, 720);
    glutCreateWindow("Lost Temple Escape");

    init();

    glutDisplayFunc(renderScene);
    glutReshapeFunc(reshape);
    glutIdleFunc(update);

    glutKeyboardFunc(keyboardDown);
    glutKeyboardUpFunc(keyboardUp);
    glutMouseFunc(mouseButton);
    glutMotionFunc(mouseMotion);

    glutMainLoop();
    return 0;
}