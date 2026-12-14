// Host test for the mod-tap logic in tap_hold.h. It has no framework and needs
// no Pico headers:
//
//   mkdir -p build/host
//   g++ -std=c++20 -Wall -Wextra -Werror -I. tests/tap_hold_test.cc -o build/host/tap_hold_test
//   build/host/tap_hold_test

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <vector>

#include "tap_hold.h"

namespace {

constexpr uint8_t kEnter = 0x28;
constexpr uint8_t kA = 0x04;
constexpr uint8_t kRightShift = 0xE5;
constexpr uint32_t kTickMs = 5;

using Report = std::vector<uint8_t>;

bool Has(const Report& report, uint8_t keycode) {
  for (uint8_t kc : report) {
    if (kc == keycode) {
      return true;
    }
  }
  return false;
}

// Steps the keys in the order of KeyScan::InputTick. The mod-tap key is a
// custom key at index 0, and the plain key A is at index 1. Every tick takes
// 5 ms, and a key event happens on the tick where the state changed.
class FakeScan {
 public:
  using Mt = ModTapLogic<kRightShift, kEnter>;

  FakeScan() { arbiter_.Resize(2); }

  // The Host interface of ModTapLogic.
  void AddKeycode(uint8_t keycode) { report_.push_back(keycode); }
  bool BeginTapHold(size_t key_idx) { return arbiter_.Begin(key_idx); }
  void ResolveTapHold(size_t key_idx, bool hold, Keycode tap) {
    arbiter_.Resolve(key_idx, hold, tap);
  }
  void TapKeycode(Keycode kc) { arbiter_.Tap(kc); }

  void SetModTap(bool down) { mt_down_ = down; }
  void SetA(bool down) { a_down_ = down; }

  void Tick(int count = 1) {
    for (int i = 0; i < count; ++i) {
      OneTick();
    }
  }

  const std::vector<Report>& reports() const { return reports_; }
  size_t NumTicks() const { return reports_.size(); }

 private:
  void OneTick() {
    report_.clear();
    emit_.clear();
    now_us_ += static_cast<uint64_t>(kTickMs) * 1000;

    const bool mt_event = mt_down_ != mt_was_down_;
    mt_was_down_ = mt_down_;
    mod_tap_.OnState(mt_down_, 0, now_us_, *this);
    if (mt_event) {
      mod_tap_.OnEvent(mt_down_, 0, now_us_, *this);
    }

    const bool a_event = a_down_ != a_was_down_;
    a_was_down_ = a_down_;
    const Keycode a = Keycode{kA, false, 0};
    if (a_down_) {
      const bool held_back =
          a_event ? arbiter_.FilterPress(1) : arbiter_.IsHeldBack(1);
      if (!held_back) {
        report_.push_back(a.keycode);
      }
    } else if (a_event) {
      arbiter_.FilterRelease(1, a);
    }

    arbiter_.EndTick(&emit_);
    for (const Keycode& kc : emit_) {
      report_.push_back(kc.keycode);
    }
    reports_.push_back(report_);
  }

  TapHoldArbiter arbiter_;
  Mt mod_tap_;
  Report report_;
  std::vector<Keycode> emit_;
  std::vector<Report> reports_;
  uint64_t now_us_ = 0;
  bool mt_down_ = false;
  bool mt_was_down_ = false;
  bool a_down_ = false;
  bool a_was_down_ = false;
};

const char* g_case = "";
const FakeScan* g_scan = nullptr;

void Fail(const char* what) {
  std::printf("FAIL: %s: %s\nreports (one per %u ms tick):\n", g_case, what,
              kTickMs);
  for (size_t i = 0; i < g_scan->NumTicks(); ++i) {
    const Report& report = g_scan->reports()[i];
    if (report.empty()) {
      continue;
    }
    std::printf("  tick %3zu:", i);
    for (uint8_t kc : report) {
      std::printf(" 0x%02X", kc);
    }
    std::printf("\n");
  }
  std::exit(1);
}

#define EXPECT(cond)  \
  do {                \
    if (!(cond)) {    \
      Fail(#cond);    \
    }                 \
  } while (0)

// The index of the first report that has the keycode, or -1.
int FirstWith(const FakeScan& scan, uint8_t keycode) {
  for (size_t i = 0; i < scan.NumTicks(); ++i) {
    if (Has(scan.reports()[i], keycode)) {
      return static_cast<int>(i);
    }
  }
  return -1;
}

void Begin(const char* name, const FakeScan& scan) {
  g_case = name;
  g_scan = &scan;
}

// MT down, A down, A up, MT up, all inside the term: Enter comes first, then A
// is replayed. Shift never shows up.
void TestReplayOrderWhenTapped() {
  FakeScan scan;
  Begin("tap with A pressed and released inside", scan);
  scan.SetModTap(true);
  scan.Tick(2);
  scan.SetA(true);
  scan.Tick(2);
  scan.SetA(false);
  scan.Tick(2);
  scan.SetModTap(false);
  scan.Tick(20);

  const int enter = FirstWith(scan, kEnter);
  const int a = FirstWith(scan, kA);
  EXPECT(enter >= 0);
  EXPECT(a >= 0);
  EXPECT(enter < a);
  EXPECT(FirstWith(scan, kRightShift) == -1);
}

// MT down, A down, A up, then MT is held past the term: A is replayed with
// Shift, and never without it.
void TestReplayWithModifierWhenHeld() {
  FakeScan scan;
  Begin("hold with A pressed and released inside", scan);
  scan.SetModTap(true);
  scan.Tick(2);
  scan.SetA(true);
  scan.Tick(2);
  scan.SetA(false);
  scan.Tick(60);

  bool both = false;
  for (const Report& report : scan.reports()) {
    if (Has(report, kA)) {
      EXPECT(Has(report, kRightShift));
      both = true;
    }
  }
  EXPECT(both);
  EXPECT(FirstWith(scan, kEnter) == -1);
}

// A short tap is reported for exactly two consecutive ticks.
void TestTapLength() {
  FakeScan scan;
  Begin("plain tap", scan);
  scan.SetModTap(true);
  scan.Tick(10);  // 50 ms
  scan.SetModTap(false);
  scan.Tick(10);

  const int first = FirstWith(scan, kEnter);
  EXPECT(first >= 0);
  int count = 0;
  for (const Report& report : scan.reports()) {
    count += Has(report, kEnter) ? 1 : 0;
  }
  EXPECT(count == 2);
  EXPECT(Has(scan.reports()[first + 1], kEnter));
}

// Held for 250 ms: Shift from the tick that is 200 ms after the press, and no
// Enter.
void TestHold() {
  FakeScan scan;
  Begin("plain hold", scan);
  scan.Tick(3);
  const size_t press = scan.NumTicks();
  scan.SetModTap(true);
  scan.Tick(50);  // 250 ms
  scan.SetModTap(false);
  scan.Tick(10);

  constexpr size_t kTermTicks = 200 / kTickMs;
  for (size_t k = 0; k < 50; ++k) {
    EXPECT(Has(scan.reports()[press + k], kRightShift) == (k >= kTermTicks));
  }
  EXPECT(FirstWith(scan, kEnter) == -1);
}

// Tap, then press again inside the term and hold: Enter repeats for as long as
// the key is down.
void TestQuickTapRepeat() {
  FakeScan scan;
  Begin("quick tap repeat", scan);
  scan.SetModTap(true);
  scan.Tick(5);
  scan.SetModTap(false);
  scan.Tick(10);  // 50 ms later

  const size_t press = scan.NumTicks();
  scan.SetModTap(true);
  scan.Tick(30);  // 150 ms, which is longer than the term from the tap
  const size_t release = scan.NumTicks();
  scan.SetModTap(false);
  scan.Tick(10);

  for (size_t i = press + 1; i < release; ++i) {
    EXPECT(Has(scan.reports()[i], kEnter));
  }
  EXPECT(!Has(scan.reports()[release], kEnter));
  EXPECT(FirstWith(scan, kRightShift) == -1);
}

}  // namespace

int main() {
  TestReplayOrderWhenTapped();
  TestReplayWithModifierWhenHeld();
  TestTapLength();
  TestHold();
  TestQuickTapRepeat();
  std::printf("ok: 5 tests\n");
  return 0;
}
