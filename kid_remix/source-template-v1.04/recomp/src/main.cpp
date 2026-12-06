// v1.01 — Title entry point with bounded shutdown.
// SPDX-License-Identifier: MIT
// Copyright (c) 2026 dcmpbass
#include <rex/app/title_app.h>

#include "generated/default/kid_init.h"
#include "shutdown_guard.h"

namespace {

class KillerIsDeadApp final : public rex::app::TitleApp {
 public:
  KillerIsDeadApp() : TitleApp("kid", kPPCImageConfig) {}
  ~KillerIsDeadApp() override { remix::DisarmShutdownGuard(); }

 protected:
  rex::Result<void> OnInit() override {
    REX_TRY_VOID(TitleApp::OnInit());
    remix::InstallShutdownGuard();
    if (rex::app::IsShutdownRequested()) {
      remix::ArmShutdownDeadline();
    }
    return {};
  }

  void OnStop() override {
    remix::ArmShutdownDeadline();
    TitleApp::OnStop();
  }
};

}  // namespace

REX_TITLE_APP(KillerIsDeadApp)
