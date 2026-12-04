#include "launcher_messages.h"
#include "launcher_model.h"
#include "validation_controller.h"

#include <chrono>
#include <iostream>
#include <string>
#include <thread>
#include <vector>

namespace la = ayther::doki;

namespace {

int fail(const std::string &msg) {
    std::cerr << "FAIL: " << msg << "\n";
    return 1;
}

std::vector<la::OptionDescriptor> sample_descriptors() {
    la::OptionDescriptor rom;
    rom.id = "rom";
    rom.flag = "--rom";
    rom.kind = la::OptionKind::path;
    rom.required = true;
    la::OptionDescriptor take;
    take.id = "take";
    take.flag = "--take";
    take.kind = la::OptionKind::path;
    take.repeatable = true;
    take.required_group = "material";
    la::OptionDescriptor out;
    out.id = "output";
    out.flag = "--output";
    out.kind = la::OptionKind::path;
    out.required = true;
    return {rom, take, out};
}

} // namespace

int main() {
    // T-DOKI-3: a response with an old token is discarded
    {
        la::LauncherModel model(sample_descriptors());
        model.set("--rom", "C:/roms/game.md");
        model.add_take("C:/takes/a.ayr");
        model.set("--output", "C:/out");

        la::PreflightResult newer;
        newer.ok = true;
        if (!model.apply_validation_result(2, 2, newer)) {
            return fail("expected current token 2 to be applied");
        }
        if (!model.can_start()) {
            return fail("expected can_start() == true after valid token 2");
        }

        la::PreflightResult stale;
        stale.ok = false;
        stale.issues.push_back({"--rom", "material_not_found", {}});
        if (model.apply_validation_result(1, 2, stale)) {
            return fail("T-DOKI-3: stale token 1 should have been discarded");
        }
        if (!model.issues().empty() || !model.can_start()) {
            return fail("T-DOKI-3: stale token overwrote model state");
        }
    }

    // T-DOKI-9: a simulated `serve` taking 1 s produces "validation unavailable" within 250 ms
    // and keeps Start disabled.
    {
        la::LauncherModel model(sample_descriptors());
        model.set("--rom", "C:/roms/game.md");
        model.add_take("C:/takes/a.ayr");
        model.set("--output", "C:/out");

        la::ValidationController controller(
            [](std::string_view, std::uint64_t, const la::DokiRequest &) {
                std::this_thread::sleep_for(std::chrono::milliseconds{1000});
                la::PreflightResult res;
                res.ok = true;
                return res;
            },
            std::chrono::milliseconds{250});

        const auto t0 = std::chrono::steady_clock::now();
        controller.validate_with_budget(model, model.request());
        const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - t0);

        if (!model.validation_unavailable()) {
            return fail("T-DOKI-9: expected validation_unavailable() == true after 250 ms budget");
        }
        if (model.can_start()) {
            return fail("T-DOKI-9: expected Start disabled while validation is unavailable");
        }
        if (elapsed.count() > 600) {
            return fail("T-DOKI-9: validate_with_budget waited too long (" +
                        std::to_string(elapsed.count()) + " ms)");
        }
        if (la::launcher_text(la::LauncherLanguage::spanish,
                              la::LauncherText::validation_unavailable) !=
                "Validación no disponible" ||
            la::launcher_text(la::LauncherLanguage::english,
                              la::LauncherText::validation_unavailable) !=
                "Validation unavailable") {
            return fail("T-DOKI-9: localized validation_unavailable strings mismatch");
        }
    }

    // Fast form validation followed by background materials validation
    {
        la::LauncherModel model(sample_descriptors());
        model.set("--rom", "C:/roms/game.md");
        model.add_take("C:/takes/a.ayr");
        model.set("--output", "C:/out");

        la::ValidationController controller(
            [](std::string_view level, std::uint64_t, const la::DokiRequest &) {
                la::PreflightResult res;
                if (level == "form") {
                    res.ok = true;
                } else {
                    std::this_thread::sleep_for(std::chrono::milliseconds{20});
                    res.ok = false;
                    res.issues.push_back({"--rom", "material_not_found", {}});
                }
                return res;
            },
            std::chrono::milliseconds{250});

        controller.validate_with_budget(model, model.request());
        if (model.validation_unavailable() || !model.can_start()) {
            return fail("expected form validation to succeed and allow start temporarily");
        }
        for (int i = 0; i < 40 && controller.materials_pending(); ++i) {
            std::this_thread::sleep_for(std::chrono::milliseconds{10});
            controller.poll(model);
        }
        controller.poll(model);
        if (model.issue_of("--rom") != "material_not_found" || model.can_start()) {
            return fail("expected background materials validation to flag --rom and block start");
        }
    }

    return 0;
}
