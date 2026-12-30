// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include "Test.h"
#include "WorldGeom.h"

#include <Simulation/Clock.h>
#include <Simulation/Simulator.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <utility>

namespace {

Simulation::Simulator makeSim(Simulation::World world)
{
    Simulation::Simulator sim_;
    sim_.setWorld(std::move(world));
    return sim_;
}

void runTicks(Simulation::Simulator& sim, int count, Simulation::MoveCommand command)
{
    for (int i_ = 0; i_ < count; ++i_) {
        sim.tick(command);
    }
}

} // namespace

TEST(StairsClimbValidSteps)
{
    Simulation::Simulator sim_ = makeSim(Geom::stairs());
    CHECK(sim_.spawn(64.0, 64.0, 0.0));
    Simulation::MoveCommand command_;
    command_.forward = 1.0;
    runTicks(sim_, 400, command_);
    CHECK(sim_.player().x > 200.0);
    CHECK(std::abs(sim_.player().z - 48.0) < 0.05);
    CHECK(sim_.player().grounded);
}

TEST(StepUpSmoothsEyeWithoutChangingBodyZ)
{
    Simulation::Simulator sim_ = makeSim(Geom::twoRooms(16.0, 160.0, false));
    CHECK(sim_.spawn(200.0, 128.0, 0.0));
    Simulation::MoveCommand command_;
    command_.forward = 1.0;
    bool stepped_ = false;
    double bodyZ_ = 0.0;
    for (int i_ = 0; i_ < 200; ++i_) {
        const double beforeZ_ = sim_.player().z;
        sim_.tick(command_);
        if (!stepped_ && sim_.player().z > beforeZ_ + 1.0) {
            stepped_ = true;
            bodyZ_ = sim_.player().z;
            CHECK(std::abs(bodyZ_ - 16.0) < 1.0e-6);
            CHECK(sim_.player().eyeOffset < -15.0);
            CHECK(sim_.cameraPose().z < bodyZ_ + sim_.config().player.eyeHeight - 1.0);
            CHECK(sim_.cameraPose().z >= bodyZ_ + sim_.config().player.minEyeHeight - 1.0e-9);
            const int recoverTicks_ = static_cast<int>(
                std::llround(sim_.config().player.viewHeightSmoothTime * sim_.config().tickHz));
            for (int t_ = 0; t_ < recoverTicks_; ++t_) {
                sim_.tick(command_);
                CHECK(std::abs(sim_.player().z - 16.0) < 1.0e-6);
            }
            CHECK(std::abs(sim_.player().eyeOffset) < 1.0e-9);
            CHECK(std::abs(sim_.cameraPose().z - (16.0 + sim_.config().player.eyeHeight)) < 1.0e-9);
            break;
        }
    }
    CHECK(stepped_);
}

void advanceToWallTime(Simulation::Simulator& sim, double& wall, double target, double frameSeconds,
                       Simulation::MoveCommand command)
{
    while (wall + 1.0e-12 < target) {
        const double dt_ = std::min(frameSeconds, target - wall);
        const int ticks_ = sim.clock().consume(dt_);
        for (int i_ = 0; i_ < ticks_; ++i_) {
            sim.tick(command);
        }
        wall += dt_;
    }
}

TEST(StepUpEyeSmoothingIsIndependentOfFrameRate)
{
    const double rates_[] = {30.0, 60.0, 144.0};
    const double samples_[] = {0.02, 0.04, 0.06, 0.08, 0.10};
    Simulation::MoveCommand command_;
    command_.forward = 1.0;

    int stepTick_ = -1;
    {
        Simulation::Simulator probe_ = makeSim(Geom::twoRooms(16.0, 160.0, false));
        CHECK(probe_.spawn(200.0, 128.0, 0.0));
        for (int i_ = 1; i_ <= 200; ++i_) {
            const double beforeZ_ = probe_.player().z;
            probe_.tick(command_);
            if (probe_.player().z > beforeZ_ + 1.0) {
                stepTick_ = i_;
                break;
            }
        }
    }
    CHECK(stepTick_ > 0);
    const double stepTime_ = static_cast<double>(stepTick_) / 120.0;
    const double smoothTime_ = 0.1;

    double referenceEye_[5] = {};
    for (int rateIndex_ = 0; rateIndex_ < 3; ++rateIndex_) {
        Simulation::Simulator sim_ = makeSim(Geom::twoRooms(16.0, 160.0, false));
        CHECK(sim_.spawn(200.0, 128.0, 0.0));
        double wall_ = 0.0;
        const double frame_ = 1.0 / rates_[rateIndex_];
        for (int sampleIndex_ = 0; sampleIndex_ < 5; ++sampleIndex_) {
            advanceToWallTime(sim_, wall_, stepTime_ + samples_[sampleIndex_], frame_, command_);
            const double eye_ = sim_.interpolatedCamera(sim_.clock().interpolationAlpha()).z;
            if (rateIndex_ == 0) {
                referenceEye_[sampleIndex_] = eye_;
            } else {
                CHECK(std::abs(eye_ - referenceEye_[sampleIndex_]) < 1.0e-6);
            }
        }
        // Interpolation shows the previous tick at alpha 0, so the displayed
        // eye can still be one recovery step behind when the offset hits 0.
        // One extra tick also covers accumulator rounding at a frame boundary.
        advanceToWallTime(sim_, wall_, stepTime_ + smoothTime_ + sim_.clock().tickSeconds(), frame_,
                          command_);
        CHECK(std::abs(sim_.player().eyeOffset) < 1.0e-6);
        CHECK(std::abs(sim_.interpolatedCamera(sim_.clock().interpolationAlpha()).z -
                       (16.0 + sim_.config().player.eyeHeight)) < 1.0e-4);
        CHECK(std::abs(sim_.player().z - 16.0) < 1.0e-6);
        CHECK(wall_ + 1.0e-12 >= stepTime_ + smoothTime_);
    }

    Simulation::SimulationConfig slow_;
    slow_.tickHz = 60.0;
    Simulation::Simulator slowSim_(slow_);
    slowSim_.setWorld(Geom::twoRooms(16.0, 160.0, false));
    CHECK(slowSim_.spawn(200.0, 128.0, 0.0));
    bool slowStepped_ = false;
    for (int i_ = 0; i_ < 200; ++i_) {
        const double beforeZ_ = slowSim_.player().z;
        slowSim_.tick(command_);
        if (!slowStepped_ && slowSim_.player().z > beforeZ_ + 1.0) {
            slowStepped_ = true;
            const int recoverTicks_ = static_cast<int>(std::llround(smoothTime_ * slow_.tickHz));
            for (int t_ = 0; t_ < recoverTicks_; ++t_) {
                slowSim_.tick(command_);
            }
            CHECK(std::abs(slowSim_.player().eyeOffset) < 1.0e-6);
            break;
        }
    }
    CHECK(slowStepped_);
}

TEST(InterpolatedEyeStaysUnderALowerCeiling)
{
    Simulation::Simulator sim_ = makeSim(Geom::twoRooms(0.0, 45.0, false));
    // The low ceiling belongs to the back room. Spawn inside it so the
    // footprint strictly occupies that sector. Tangent contact from the front
    // room is not overlap.
    CHECK(sim_.spawn(300.0, 128.0, 180.0));
    Simulation::MoveCommand command_;
    command_.forward = 1.0;
    const double headRoom_ = sim_.config().player.height - sim_.config().player.eyeHeight;
    bool sawClamp_ = false;
    for (int i_ = 0; i_ < 200; ++i_) {
        sim_.tick(command_);
        const double limit_ = sim_.player().ceilingHeight - headRoom_;
        if (sim_.player().ceilingHeight < 128.0) {
            sawClamp_ = true;
        }
        const double alphas_[] = {0.0, 0.25, 0.5, 0.75, 1.0};
        for (double alpha_ : alphas_) {
            CHECK(sim_.interpolatedCamera(alpha_).z <= limit_ + 1.0e-9);
            CHECK(sim_.interpolatedCamera(alpha_).z < sim_.player().ceilingHeight);
        }
        CHECK(sim_.cameraPose().z <= limit_ + 1.0e-9);
    }
    CHECK(sawClamp_);
    CHECK(sim_.player().x >= 256.0 + sim_.config().player.radius - 0.05);
}

TEST(ContactToleranceRejectsAWideBand)
{
    Simulation::SimulationConfig config_;
    CHECK(Simulation::simulationConfigValid(config_));
    config_.contactTolerance = 0.01;
    CHECK(Simulation::simulationConfigValid(config_));
    config_.contactTolerance = 0.0100001;
    CHECK(!Simulation::simulationConfigValid(config_));
}

TEST(RepeatedStairsBoundEyeOffset)
{
    Simulation::Simulator sim_ = makeSim(Geom::stairs());
    CHECK(sim_.spawn(64.0, 64.0, 0.0));
    Simulation::MoveCommand command_;
    command_.forward = 1.0;
    const double bound_ =
        sim_.config().player.eyeHeight - sim_.config().player.minEyeHeight;
    for (int i_ = 0; i_ < 400; ++i_) {
        sim_.tick(command_);
        CHECK(sim_.player().eyeOffset <= 1.0e-9);
        CHECK(sim_.player().eyeOffset >= -bound_ - 1.0e-9);
        CHECK(sim_.cameraPose().z + 1.0e-9 >= sim_.player().z + sim_.config().player.minEyeHeight);
        CHECK(sim_.cameraPose().z <= sim_.player().ceilingHeight -
                                         (sim_.config().player.height - sim_.config().player.eyeHeight) +
                                         1.0e-9);
    }
    CHECK(sim_.player().x > 200.0);
    CHECK(std::abs(sim_.player().z - 48.0) < 0.05);
}

TEST(SmallDropStillFallsUnderGravity)
{
    Simulation::Simulator sim_ = makeSim(Geom::twoRooms(-8.0, 128.0, false));
    CHECK(sim_.spawn(200.0, 128.0, 0.0));
    Simulation::MoveCommand command_;
    command_.forward = 1.0;
    bool sawFall_ = false;
    for (int i_ = 0; i_ < 200; ++i_) {
        sim_.tick(command_);
        if (!sim_.player().grounded && sim_.player().z < -0.5) {
            sawFall_ = true;
            CHECK(sim_.player().velocityZ < 0.0);
            break;
        }
    }
    CHECK(sawFall_);
}

TEST(OversizedStepsBlockMovement)
{
    Simulation::Simulator sim_ = makeSim(Geom::twoRooms(32.0, 160.0, false));
    CHECK(sim_.spawn(128.0, 128.0, 0.0));
    Simulation::MoveCommand command_;
    command_.forward = 1.0;
    runTicks(sim_, 300, command_);
    CHECK(sim_.player().x <= 256.0 - sim_.config().player.radius + 0.05);
    CHECK(std::abs(sim_.player().z - 0.0) < 0.05);
}

TEST(LowCeilingRejectsPassage)
{
    Simulation::Simulator sim_ = makeSim(Geom::twoRooms(0.0, 40.0, false));
    CHECK(sim_.spawn(128.0, 128.0, 0.0));
    Simulation::MoveCommand command_;
    command_.forward = 1.0;
    runTicks(sim_, 300, command_);
    CHECK(sim_.player().x <= 256.0 - sim_.config().player.radius + 0.05);
}

TEST(GravityLandsOnFloor)
{
    Simulation::Simulator sim_ = makeSim(Geom::closedRoom());
    CHECK(sim_.spawn(128.0, 128.0, 0.0));
    Simulation::PlayerState air_ = sim_.player();
    air_.z = 48.0;
    air_.grounded = false;
    air_.velocityZ = 0.0;
    sim_.setPlayer(air_);
    Simulation::MoveCommand idle_;
    runTicks(sim_, 240, idle_);
    CHECK(sim_.player().grounded);
    CHECK(std::abs(sim_.player().z - 0.0) < 1e-6);
    CHECK(std::abs(sim_.player().velocityZ - 0.0) < 1e-9);
}

TEST(DiagonalMovementHasNoSpeedBonus)
{
    Simulation::Simulator axis_ = makeSim(Geom::closedRoom(1024.0));
    Simulation::Simulator diag_ = makeSim(Geom::closedRoom(1024.0));
    CHECK(axis_.spawn(512.0, 512.0, 0.0));
    CHECK(diag_.spawn(512.0, 512.0, 0.0));
    Simulation::MoveCommand forward_;
    forward_.forward = 1.0;
    Simulation::MoveCommand diagonal_;
    diagonal_.forward = 1.0;
    diagonal_.strafe = 1.0;
    runTicks(axis_, 60, forward_);
    runTicks(diag_, 60, diagonal_);
    const double axisDist_ = std::hypot(axis_.player().x - 512.0, axis_.player().y - 512.0);
    const double diagDist_ = std::hypot(diag_.player().x - 512.0, diag_.player().y - 512.0);
    CHECK(std::abs(axisDist_ - diagDist_) < 1e-6);
}

TEST(IdenticalCommandsProduceIdenticalStates)
{
    Simulation::CommandLog log_;
    Simulation::Simulator record_ = makeSim(Geom::closedRoom());
    CHECK(record_.spawn(80.0, 90.0, 15.0));
    for (int i_ = 0; i_ < 50; ++i_) {
        Simulation::MoveCommand command_;
        command_.forward = (i_ % 3 == 0) ? 1.0 : 0.25;
        command_.strafe = (i_ % 2 == 0) ? -1.0 : 0.5;
        command_.yawDelta = (i_ % 5 == 0) ? 3.0 : -1.5;
        command_.run = (i_ % 7) == 0;
        record_.tick(command_, log_);
    }

    Simulation::Simulator replay_ = makeSim(Geom::closedRoom());
    CHECK(replay_.spawn(80.0, 90.0, 15.0));
    replay_.replay(log_);
    CHECK(Simulation::playerStatesEqual(record_.player(), replay_.player()));
}

TEST(FrameRateDoesNotChangeSimulationResult)
{
    auto simulate_ = [](double frameSeconds) {
        Simulation::Simulator sim_ = makeSim(Geom::closedRoom(1024.0));
        CHECK(sim_.spawn(512.0, 512.0, 0.0));
        Simulation::MoveCommand command_;
        command_.forward = 1.0;
        command_.yawDelta = 0.5;
        double elapsed_ = 0.0;
        while (elapsed_ + 1.0e-12 < 1.0) {
            const int ticks_ = sim_.clock().consume(frameSeconds);
            for (int i_ = 0; i_ < ticks_; ++i_) {
                sim_.tick(command_);
            }
            elapsed_ += frameSeconds;
        }
        return sim_.player();
    };

    const Simulation::PlayerState a_ = simulate_(1.0 / 30.0);
    const Simulation::PlayerState b_ = simulate_(1.0 / 60.0);
    const Simulation::PlayerState c_ = simulate_(1.0 / 120.0);
    CHECK(Simulation::playerStatesEqual(a_, b_));
    CHECK(Simulation::playerStatesEqual(b_, c_));
}

TEST(ClockClampsTicksAfterAStall)
{
    Simulation::FixedClock clock_;
    const int ticks_ = clock_.consume(1.0);
    CHECK(ticks_ <= clock_.config().maxTicksPerFrame);
    CHECK_EQ(ticks_, clock_.config().maxTicksPerFrame);
    CHECK(clock_.lastDroppedTicks() > 0);
    CHECK(clock_.droppedTicks() == static_cast<std::uint64_t>(clock_.lastDroppedTicks()));

    Simulation::SimulationConfig config_;
    config_.maxTicksPerFrame = 3;
    clock_.setConfig(config_);
    CHECK_EQ(clock_.consume(1.0), 3);
    CHECK_EQ(clock_.lastDroppedTicks(), 117);
    CHECK_EQ(clock_.droppedTicks(), static_cast<std::uint64_t>(117));
    clock_.setMaxTicksPerFrame(5);
    CHECK_EQ(clock_.config().maxTicksPerFrame, 5);
}

TEST(ExactStepAndHeadroomBoundaries)
{
    {
        Simulation::Simulator sim_ = makeSim(Geom::twoRooms(24.0, 160.0, false));
        CHECK(sim_.spawn(128.0, 128.0, 0.0));
        Simulation::MoveCommand command_;
        command_.forward = 1.0;
        runTicks(sim_, 300, command_);
        CHECK(sim_.player().x > 270.0);
        CHECK(std::abs(sim_.player().z - 24.0) < 0.05);
    }
    {
        Simulation::Simulator sim_ = makeSim(Geom::twoRooms(24.01, 160.0, false));
        CHECK(sim_.spawn(128.0, 128.0, 0.0));
        Simulation::MoveCommand command_;
        command_.forward = 1.0;
        runTicks(sim_, 300, command_);
        CHECK(sim_.player().x <= 256.0 - sim_.config().player.radius + 0.05);
    }
    {
        Simulation::Simulator sim_ = makeSim(Geom::twoRooms(0.0, 56.0, false));
        CHECK(sim_.spawn(128.0, 128.0, 0.0));
        Simulation::MoveCommand command_;
        command_.forward = 1.0;
        runTicks(sim_, 300, command_);
        CHECK(sim_.player().x > 270.0);
    }
    {
        Simulation::Simulator sim_ = makeSim(Geom::twoRooms(0.0, 55.99, false));
        CHECK(sim_.spawn(128.0, 128.0, 0.0));
        Simulation::MoveCommand command_;
        command_.forward = 1.0;
        runTicks(sim_, 300, command_);
        CHECK(sim_.player().x <= 256.0 - sim_.config().player.radius + 0.05);
    }
}

TEST(DroppingOffALedgeFallsToTheLowerFloor)
{
    Simulation::World world_ = Geom::twoRooms(-32.0, 128.0, false);
    Simulation::Simulator sim_ = makeSim(std::move(world_));
    CHECK(sim_.spawn(200.0, 128.0, 0.0));
    Simulation::MoveCommand command_;
    command_.forward = 1.0;
    runTicks(sim_, 200, command_);
    CHECK(sim_.player().x > 280.0);
    runTicks(sim_, 120, Simulation::MoveCommand{});
    CHECK(sim_.player().grounded);
    CHECK(std::abs(sim_.player().z + 32.0) < 0.05);
}
