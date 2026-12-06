// v1.00 — Bounded signal and teardown watchdog.
// SPDX-License-Identifier: MIT
// Copyright (c) 2026 dcmpbass
#pragma once

namespace remix {

// Install after the app's signal handlers so they can request normal shutdown.
void InstallShutdownGuard();
void ArmShutdownDeadline();
void DisarmShutdownGuard();

}  // namespace remix
