// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace Simulation {

using SectorId = int;

struct Vec2 {
    double x = 0.0;
    double y = 0.0;
};

struct Sector {
    double floorHeight = 0.0;
    double ceilingHeight = 128.0;
    // Generic grouping key. The map adapter copies format-specific tags here.
    int tag = 0;
};

// Generic collision segment. One-sided lines have backSector < 0 and are solid.
// blocking is a translated impassable flag; Simulation never inspects map bits.
struct Segment {
    Vec2 a;
    Vec2 b;
    int frontSector = 0;
    int backSector = -1;
    bool blocking = false;
};

enum class ChildKind {
    Node,
    Subsector,
};

struct BspChild {
    ChildKind kind = ChildKind::Node;
    int index = 0;
};

// Optional partition used only for point-to-sector queries. Collision itself
// walks every segment.
struct BspNode {
    double x = 0.0;
    double y = 0.0;
    double dx = 0.0;
    double dy = 0.0;
    BspChild rightChild;
    BspChild leftChild;
};

enum class MovePlane {
    Floor,
    Ceiling,
};

enum class MoverState {
    Idle,
    Moving,
};

enum class ObstructionPolicy {
    Reverse,
    Stop,
};

// Shared vertical mover. Door and lift controllers set the target, speed and
// obstruction policy; the simulator advances every active mover each tick.
struct SectorMover {
    SectorId sector = -1;
    MovePlane plane = MovePlane::Ceiling;
    double targetHeight = 0.0;
    double speed = 0.0;
    MoverState state = MoverState::Idle;
    ObstructionPolicy obstruction = ObstructionPolicy::Reverse;
    bool active = false;
};

enum class DoorPhase {
    Closed,
    Opening,
    Open,
    Closing,
};

struct Door {
    SectorId sector = -1;
    double closedHeight = 0.0;
    double openHeight = 124.0;
    double speed = 70.0;
    double waitSeconds = 150.0 / 35.0;
    bool stayOpen = false;
    // Manual Use retrigger: an open or opening door starts closing, and a
    // closing door reopens. Other activations follow the conflict rule.
    bool manual = false;
    DoorPhase phase = DoorPhase::Closed;
    double waitRemaining = 0.0;
    double retriggerRemaining = 0.0;
    bool activatedThisTick = false;
    int mover = -1;
};

enum class LiftPhase {
    High,
    Lowering,
    WaitingLow,
    Raising,
    WaitingHigh,
    Low,
};

struct Lift {
    SectorId sector = -1;
    double high = 0.0;
    double low = -64.0;
    double speed = 70.0;
    double waitSeconds = 105.0 / 35.0;
    bool autoReturn = true;
    LiftPhase phase = LiftPhase::High;
    double waitRemaining = 0.0;
    int mover = -1;
};

enum class TriggerKind {
    Use,
    WalkOver,
};

enum class RepeatMode {
    OneShot,
    Repeatable,
};

enum class ActionKind {
    None,
    DoorOpenWaitClose,
    DoorOpenStay,
    DoorClose,
    LiftLowerWaitRaise,
    LiftRaise,
};

struct Action {
    ActionKind kind = ActionKind::None;
    // 0 means the back sector of the activating line.
    int tag = 0;
    double speed = 70.0;
    double waitSeconds = 150.0 / 35.0;
    bool stayOpen = false;
    bool manual = false;
    double openClearance = 4.0;
};

struct Trigger {
    int segment = -1;
    TriggerKind kind = TriggerKind::Use;
    RepeatMode repeat = RepeatMode::Repeatable;
    Action action;
    bool spent = false;
};

// Read-only copy of the authoritative sector heights, published once per tick.
struct HeightSnapshot {
    std::vector<double> floor;
    std::vector<double> ceiling;
    std::uint64_t version = 0;
};

struct World {
    // Current authoritative heights. Collision and movers read and write these.
    std::vector<Sector> sectors;
    // Original heights captured when the world is installed. Immutable after
    // that; the renderer snapshot is published from sectors, not from here.
    std::vector<Sector> restSectors;
    std::vector<Segment> segments;
    std::vector<BspNode> nodes;
    std::vector<int> subsectorSectors;
    std::vector<SectorMover> movers;
    std::vector<Door> doors;
    std::vector<Lift> lifts;
    std::vector<Trigger> triggers;
    std::vector<int> pendingCrossings;
    HeightSnapshot snapshot;
    std::uint64_t heightVersion = 0;
};

struct Support {
    bool valid = false;
    int sector = -1;
    double floorHeight = 0.0;
    double ceilingHeight = 0.0;
};

[[nodiscard]] bool worldValid(const World& world);
[[nodiscard]] bool segmentSolid(const Segment& segment);
[[nodiscard]] double segmentLength(const Segment& segment);
[[nodiscard]] double distancePointSegment(Vec2 point, const Segment& segment);
[[nodiscard]] Vec2 closestPointOnSegment(Vec2 point, const Segment& segment);

// Point-on-side matches the classic BSP rule used by Map: negative cross is
// the right/front child. Exact ties follow the same axis-aligned choices.
[[nodiscard]] int pointOnSide(double x, double y, const BspNode& node);

[[nodiscard]] std::optional<int> findSector(const World& world, double x, double y);
// Even-odd crossing test against blocking segments. Independent of linedef
// winding, so a point outside a closed map is rejected even when a BSP leaf
// still names a sector.
[[nodiscard]] bool pointInsideWorld(const World& world, double x, double y);

// Highest floor and lowest ceiling among sectors the cylinder footprint
// touches. A sector is touched when it contains the centre or when the
// cylinder strictly enters it across a bounding segment. Tangent contact,
// distance == radius, is not overlap.
[[nodiscard]] Support querySupport(const World& world, double x, double y, double radius);

[[nodiscard]] bool playerOverlapsSector(const World& world, double x, double y, double radius,
                                        int sector);

void captureRestHeights(World& world);
void publishHeightSnapshot(World& world);

// Default conflict rule: reject a new mover on a sector plane that already
// has an active mover. Manual Use door retrigger is the documented exception
// and is handled by the door controller, not by replacing the mover.
[[nodiscard]] bool planeHasActiveMover(const World& world, int sector, MovePlane plane);
[[nodiscard]] int startMover(World& world, SectorMover mover);

} // namespace Simulation
