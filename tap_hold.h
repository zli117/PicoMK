#ifndef TAP_HOLD_H_
#define TAP_HOLD_H_

// The tap-hold logic that doesn't depend on the Pico SDK, so that
// tests/tap_hold_test.cc can run it on the host. This header must only include
// layout.h and the standard library.

#include <cstddef>
#include <cstdint>
#include <deque>
#include <vector>

#include "layout.h"

// Arbitrates between a pending tap-hold key (the owner) and the plain keys
// pressed while it is undecided.
//
// While there is an owner, plain keys that get pressed are held back: they
// aren't reported. A held back key that is released is replayed as a tap after
// the decision. Once the owner has decided, the hold back goes on until the tap
// queue has drained, so that the replays keep their order, and then the keys
// that are still pressed are reported normally.
class TapHoldArbiter {
 public:
  // Each queued tap is reported for this many ticks, followed by one empty tick
  // so that repeated taps of the same key are separate.
  static constexpr uint8_t kTapTicks = 2;

  // Sets the number of keys. Must be called before anything else.
  void Resize(size_t num_keys) { held_back_.assign(num_keys, false); }

  // Claims the single owner. Returns false if another key is the owner.
  bool Begin(size_t owner) {
    if (owner_ != kNoOwner && owner_ != owner) {
      return false;
    }
    owner_ = owner;
    return true;
  }

  // The owner has decided. A tap is queued ahead of all the replays. Does
  // nothing if `owner` isn't the owner.
  void Resolve(size_t owner, bool hold, Keycode tap) {
    if (owner_ != owner) {
      return;
    }
    owner_ = kNoOwner;
    if (!hold) {
      // A tap that is already being reported finishes first.
      queue_.insert(queue_.begin() + (tap_ticks_done_ > 0 ? 1 : 0), tap);
    }
    release_hold_back_when_drained_ = true;
    // The queue was paused while the owner was undecided. It resumes on the
    // next tick.
    skip_drain_ = true;
  }

  // Queues a tap that isn't tied to an owner.
  void Tap(Keycode kc) { queue_.push_back(kc); }

  // A plain key got a press edge. Returns true if it is held back.
  bool FilterPress(size_t idx) {
    if (owner_ == kNoOwner && !release_hold_back_when_drained_) {
      return false;
    }
    held_back_[idx] = true;
    return true;
  }

  // A plain key got a release edge. Returns true if it was held back, in which
  // case it is queued for replay.
  bool FilterRelease(size_t idx, Keycode kc) {
    if (!held_back_[idx]) {
      return false;
    }
    held_back_[idx] = false;
    queue_.push_back(kc);
    return true;
  }

  bool IsHeldBack(size_t idx) const { return held_back_[idx]; }

  // Call once per tick after all the keys. Appends the keycodes of the tap
  // that is being reported this tick to `emit`.
  void EndTick(std::vector<Keycode>* emit) {
    if (owner_ != kNoOwner) {
      return;
    }
    if (skip_drain_) {
      skip_drain_ = false;
      return;
    }
    if (!queue_.empty()) {
      if (tap_ticks_done_ < kTapTicks) {
        emit->push_back(queue_.front());
        ++tap_ticks_done_;
      } else {
        queue_.pop_front();
        tap_ticks_done_ = 0;
      }
    }
    if (queue_.empty() && release_hold_back_when_drained_) {
      release_hold_back_when_drained_ = false;
      held_back_.assign(held_back_.size(), false);
    }
  }

 private:
  static constexpr size_t kNoOwner = static_cast<size_t>(-1);

  std::vector<bool> held_back_;
  std::deque<Keycode> queue_;
  // How many reporting ticks the front of the queue has had.
  uint8_t tap_ticks_done_ = 0;
  size_t owner_ = kNoOwner;
  bool release_hold_back_when_drained_ = false;
  bool skip_drain_ = false;
};

// Mod-tap with QMK's default semantics: a tap sends TAP, holding for TERM_MS
// sends the modifier MOD, and pressing again within TERM_MS after a tap repeats
// TAP for as long as the key is held. Both are HID keycodes.
//
// Call OnState on every tick and OnEvent on every key event, OnState first.
// `Host` provides:
//   void AddKeycode(uint8_t kc);
//   bool BeginTapHold(size_t key_idx);
//   void ResolveTapHold(size_t key_idx, bool hold, Keycode tap);
//   void TapKeycode(Keycode kc);
template <uint8_t MOD, uint8_t TAP, uint32_t TERM_MS = 200>
class ModTapLogic {
 public:
  template <typename Host>
  void OnState(bool pressed, size_t idx, uint64_t now_us, Host& host) {
    KeyState& key = StateOf(idx);
    if (!pressed) {
      return;
    }
    switch (key.phase) {
      case Phase::kUndecided:
        if (now_us - key.pressed_at_us < kTermUs) {
          break;
        }
        key.phase = Phase::kHold;
        if (key.owns) {
          key.owns = false;
          host.ResolveTapHold(idx, /*hold=*/true, Keycode{});
        }
        host.AddKeycode(MOD);
        break;
      case Phase::kHold:
        host.AddKeycode(MOD);
        break;
      case Phase::kRepeat:
        host.AddKeycode(TAP);
        break;
      case Phase::kIdle:
        break;
    }
  }

  template <typename Host>
  void OnEvent(bool pressed, size_t idx, uint64_t now_us, Host& host) {
    KeyState& key = StateOf(idx);
    if (pressed) {
      if (key.has_tapped && now_us - key.last_tap_us < kTermUs) {
        key.phase = Phase::kRepeat;
      } else {
        key.phase = Phase::kUndecided;
        key.pressed_at_us = now_us;
        key.owns = host.BeginTapHold(idx);
      }
      return;
    }
    switch (key.phase) {
      case Phase::kUndecided: {
        const Keycode tap = Keycode{TAP, false, 0};
        if (key.owns) {
          host.ResolveTapHold(idx, /*hold=*/false, tap);
        } else {
          host.TapKeycode(tap);
        }
        key.owns = false;
        key.has_tapped = true;
        key.last_tap_us = now_us;
        break;
      }
      case Phase::kRepeat:
        key.last_tap_us = now_us;
        break;
      case Phase::kHold:
      case Phase::kIdle:
        break;
    }
    key.phase = Phase::kIdle;
  }

 private:
  enum class Phase : uint8_t { kIdle, kUndecided, kHold, kRepeat };

  struct KeyState {
    Phase phase = Phase::kIdle;
    // The key is the arbiter's owner.
    bool owns = false;
    bool has_tapped = false;
    uint64_t pressed_at_us = 0;
    uint64_t last_tap_us = 0;
  };

  static constexpr uint64_t kTermUs = static_cast<uint64_t>(TERM_MS) * 1000;

  // The same handler can serve several keys, so the state is per key index.
  KeyState& StateOf(size_t idx) {
    if (idx >= states_.size()) {
      states_.resize(idx + 1);
    }
    return states_[idx];
  }

  std::vector<KeyState> states_;
};

#endif /* TAP_HOLD_H_ */
