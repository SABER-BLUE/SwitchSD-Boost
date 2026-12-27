// SPDX-License-Identifier: GPL-2.0-only
#pragma once
#include <cstdint>
#include <string_view>

namespace switchsd {
struct SwipeSettings {
    bool enabled = true;
    bool right = false;
    int offset = 0;

    static SwipeSettings parse(std::string_view enable, std::string_view alignment,
                               std::string_view calibration) {
        int px = 0;
        for (char ch : calibration) {
            if (ch < '0' || ch > '9') { px = 0; break; }
            px = px * 10 + ch - '0';
            if (px > 640) px = 640;
        }
        return {enable != "false" && enable != "0",
                alignment == "true" || alignment == "1", px};
    }
};

// All access is serialized by the poller's dataMutex. HID batches are newest first.
class EdgeSwipe {
    enum class Phase { Blocked, Idle, Tracking };
    Phase phase = Phase::Blocked;
    std::uint64_t serial = 0, start = 0;
    std::uint32_t finger = 0;
    bool primed = false, waitForLift = true, contact = false;

public:
    SwipeSettings settings;

    // Discard the previous screen's contact, including any delayed release.
    void transition() {
        phase = Phase::Blocked;
        waitForLift = true;
        primed = false;
    }

    // Preserve the serial at hide, so a new stroke in the very first batch
    // still works. A finger already touching the screen must lift first.
    void hidden() {
        phase = contact ? Phase::Blocked : Phase::Idle;
        waitForLift = true;
    }

    bool allowTouch() const { return !waitForLift; }

    template<typename State>
    bool poll(const State *frames, int count, std::uint64_t ns, bool visible) {
        if (count <= 0) return false; // missing data is not a lift
        auto &latest = frames[0];
        contact = latest.count != 0;
        if (!primed || latest.sampling_number < serial) {
            primed = true;
            serial = latest.sampling_number;
            waitForLift = latest.count != 0;
            phase = waitForLift ? Phase::Blocked : Phase::Idle;
            return false;
        }
        if (visible || !settings.enabled) {
            serial = latest.sampling_number;
            if (!latest.count) waitForLift = false;
            return false;
        }

        for (int i = count - 1; i >= 0; --i) {
            const auto &s = frames[i];
            if (s.sampling_number <= serial) continue;
            serial = s.sampling_number;
            if (s.count == 0) {
                phase = Phase::Idle;
                continue;
            }
            if (s.count != 1) { phase = Phase::Blocked; continue; }
            const auto &p = s.touches[0];
            const int x = (settings.right ? 1280 - int(p.x) : int(p.x)) - settings.offset;
            if (phase == Phase::Idle) {
                phase = x <= 16 ? Phase::Tracking : Phase::Blocked;
                finger = p.finger_id;
                start = ns;
            } else if (phase == Phase::Tracking) {
                if (p.finger_id != finger || ns - start > 150'000'000ULL) {
                    phase = Phase::Blocked;
                } else if (x > 100) {
                    phase = Phase::Blocked;
                    serial = latest.sampling_number;
                    waitForLift = true;
                    return true;
                }
            }
        }
        return false;
    }
};
}
