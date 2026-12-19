#define NOMINMAX
#include "civic_sentinel/simulation.hpp"
#include <fstream>
#include <iostream>
#include <windows.h>
using namespace civic_sentinel;
namespace {
constexpr unsigned width = 640, height = 360, bytes = width * height * 4;
struct Surface {
  HDC dc = CreateCompatibleDC(nullptr);
  HBITMAP bitmap{};
  void *pixels{};
  HGDIOBJ prior{};
  HWND window{};
  bool initialize(bool verify) {
    BITMAPINFO info{};
    auto &h = info.bmiHeader;
    h.biSize = sizeof(h);
    h.biWidth = width;
    h.biHeight = -static_cast<LONG>(height);
    h.biPlanes = 1;
    h.biBitCount = 32;
    h.biCompression = BI_RGB;
    if (!dc)
      return false;
    bitmap = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &pixels, nullptr, 0);
    if (!bitmap)
      return false;
    prior = SelectObject(dc, bitmap);
    if (!prior)
      return false;
    if (verify)
      return true;
    window = CreateWindowW(
        L"STATIC", L"ALESF | Internal Affairs | Body camera review",
        WS_OVERLAPPEDWINDOW | WS_VISIBLE, CW_USEDEFAULT, CW_USEDEFAULT, 1000,
        600, nullptr, nullptr, GetModuleHandle(nullptr), nullptr);
    return window != nullptr;
  }
  bool present(const VideoFrame &frame) {
    if (frame.width != width || frame.height != height)
      return false;
    GdiFlush();
    auto *dst = static_cast<unsigned char *>(pixels);
    for (unsigned i = 0; i < bytes; i += 4) {
      dst[i] = frame.rgba[i + 2];
      dst[i + 1] = frame.rgba[i + 1];
      dst[i + 2] = frame.rgba[i];
      dst[i + 3] = 255;
    }
    if (!window)
      return GetPixel(dc, 0, 0) ==
             RGB(frame.rgba[0], frame.rgba[1], frame.rgba[2]);
    MSG msg;
    do {
      while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
      }
      if (!IsWindow(window))
        return false;
      if (IsIconic(window))
        Sleep(40);
    } while (IsIconic(window));
    RECT bounds{};
    GetClientRect(window, &bounds);
    auto output = GetDC(window);
    if (!output)
      return false;
    bool ok = StretchBlt(output, 0, 0, bounds.right, bounds.bottom, dc, 0, 0,
                         width, height, SRCCOPY) != 0;
    ReleaseDC(window, output);
    Sleep(100);
    return ok;
  }
  ~Surface() {
    if (window && IsWindow(window))
      DestroyWindow(window);
    if (prior)
      SelectObject(dc, prior);
    if (bitmap)
      DeleteObject(bitmap);
    if (dc)
      DeleteDC(dc);
  }
};
int reviewRemedies(Simulation &city, const EntityId &id, Tick now) {
  Officer command{"command", "pd", "IA commander"};
  command.internalAffairs = true;
  command.rank = PoliceRank::Captain;
  Officer reviewer{"reviewer", "pd", "Case reviewer"};
  reviewer.trafficReviewAuthority = true;
  if (!city.addOfficer(command) || !city.addOfficer(reviewer))
    return 9;
  std::string reason;
  std::cout << "IA command suspension reason (Enter to skip): ";
  if (!std::getline(std::cin, reason))
    return 7;
  if (!reason.empty()) {
    if (!city.suspendForPattern(id, command.id, reason, now++))
      return 9;
    std::cout << "Patrol suspended until tick "
              << city.officers().at("patrol").suspendedUntil << "\n";
  }
  const auto &pattern = city.patternReviews().back();
  for (const auto &item : pattern.stops) {
    const auto &stop = city.stopHistory().at(item.archiveIndex);
    for (const auto &key : stop.trafficCaseIds) {
      std::cout << key << " / " << stop.driverId << " / " << stop.statedReason
                << "\nPrior finding: "
                << (item.clip.notes.empty() ? item.missingReason
                                            : item.clip.notes)
                << "\nIA reopening reason (Enter to skip): ";
      if (!std::getline(std::cin, reason))
        return 7;
      if (reason.empty())
        continue;
      if (!city.reopenTrafficCase(id, pattern.investigatorId, key, reason,
                                  now++))
        return 9;
      const bool supported = item.clip.finding == VideoFinding::Supports;
      std::cout << (supported ? "Reviewer [1 uphold, 2 dismiss, 3 leave open]: "
                              : "Reviewer [1 uphold, 3 leave open]: ");
      std::string choice;
      if (!std::getline(std::cin, choice))
        return 7;
      if (choice == "3")
        continue;
      if (choice != "1" && !(choice == "2" && supported))
        return 7;
      std::cout << "Ruling: ";
      std::getline(std::cin, reason);
      const auto decision = choice == "1" ? TrafficCaseState::Upheld
                                          : TrafficCaseState::Dismissed;
      if (!city.resolveTrafficCase(key, reviewer.id, decision, reason, now++))
        return 9;
      if (decision == TrafficCaseState::Dismissed) {
        for (const auto &notice : city.dismissalNotices(stop.driverId)) {
          if (notice.caseId != key)
            continue;
          std::cout << "Inbox / " << stop.driverId << "\nYour citation " << key
                    << " was dismissed and removed from your record.\n"
                    << notice.ruling << "\nRefund: " << notice.refunded
                    << " credits. Balance: "
                    << city.fineBalance(stop.driverId).value()
                    << ". Remaining cases: "
                    << city.trafficRecord(stop.driverId).size() << "\n";
        }
      }
      std::cout << key
                << (city.trafficCases().at(key).state ==
                            TrafficCaseState::Dismissed
                        ? " dismissed"
                        : " upheld")
                << "\n";
    }
  }
  return 0;
}
} // namespace
int main(int argc, char **argv) {
  bool remedies = false;
  bool verify = false, audit = false, roadside = false;
  std::vector<std::string> prior;
  for (int i = 2; i < argc; ++i) {
    if (std::string_view(argv[i]) == "--verify")
      verify = true;
    else if (std::string_view(argv[i]) == "--audit")
      audit = true;
    else if (std::string_view(argv[i]) == "--stop")
      roadside = true;
    else if (std::string_view(argv[i]) == "--remedies")
      remedies = true;
    else if (std::string_view(argv[i]) == "--prior" && i + 1 < argc)
      prior.emplace_back(argv[++i]);
    else
      return 1;
  }
  if (argc < 2 || (roadside && audit) || (!prior.empty() && !roadside) ||
      (remedies && prior.empty())) {
    std::cerr
        << "Usage: footage_viewer file.rgba [--audit | --stop] "
           "[--prior earlier.rgba] [--remedies] [--verify] (640x360, 10 fps)\n";
    return 1;
  }
  std::ifstream file(argv[1], std::ios::binary | std::ios::ate);
  auto length = static_cast<std::streamoff>(file.tellg());
  if (length <= 0 || length % bytes) {
    std::cerr << "Missing or incomplete RGBA frames\n";
    return 2;
  }
  auto count = static_cast<std::size_t>(length / bytes);
  InMemoryPersistence db;
  Simulation city(db);
  Officer boss{"sgt", "pd", "Supervisor"};
  boss.rank = PoliceRank::Sergeant;
  Officer ia{"ia", "pd", "Investigator"};
  ia.internalAffairs = true;
  Agency pd{"pd", "City"};
  pd.policy.auditPercent = audit ? 100 : 0;
  if (!city.addAgency(pd) || !city.addOfficer(boss) || !city.addOfficer(ia) ||
      !city.addOfficer({"patrol", "pd", "Patrol"}))
    return 3;
  for (std::size_t i = 0; i < prior.size(); ++i) {
    TrafficStop earlier{"driver-" + std::to_string(i), "patrol",
                        "car-" + std::to_string(i)};
    earlier.statedReason = "Rolling stop (example allegation)";
    if (!city.startTrafficStop(earlier) ||
        (remedies && !city.recordTrafficAction(
                         "citation-" + std::to_string(i), earlier.civilianId,
                         earlier.officerId, TrafficAction::Citation,
                         earlier.statedReason, 0, 150)) ||
        (remedies &&
         (!city.openFineAccount(earlier.civilianId, 500) ||
          !city.payFine(earlier.civilianId, "citation-" + std::to_string(i),
                        "receipt-" + std::to_string(i), 100, 0))) ||
        !city.endTrafficStop(earlier.civilianId, 0))
      return 3;
  }
  if (!city.startTrafficStop({"driver", "patrol", "sedan", {}, false, 1}))
    return 3;
  auto video = city.officers().at("patrol").recordingId;
  if (roadside) {
    if (city.requestSupervisor("driver", 1) != "sgt" ||
        !city.arriveTrafficSupervisor("driver", "sgt", 2) ||
        !city.hearStopAccount("driver", "sgt", "driver", StopGrounds::Disputes,
                              "I stopped before the line.", 3) ||
        !city.hearStopAccount("driver", "sgt", "patrol", StopGrounds::Supports,
                              "I observed a rolling stop.", 4))
      return 3;
    const auto &r = *city.trafficStops().at("driver").review;
    std::cout << "Example stop\nDriver: " << r.driver->statement
              << "\nOfficer: " << r.officer->statement << "\n";
  } else if (!city.endTrafficStop("driver", 2) ||
             (!audit && !city.fileComplaint("caller", "patrol",
                                            Misconduct::CivilianComplaint,
                                            "Review supplied clip", 1, 3)))
    return 3;
  city.tick(4);
  city.tick(5);
  auto id = roadside ? city.trafficStops().at("driver").review->id
            : audit  ? city.cameraAudits().at(0).id
                     : city.referrals().at(0).caseId;
  if (!city.attachFootage(id, VideoSource::Body, video, "patrol", count, 6))
    return 4;
  city.tick(7);
  auto actor = roadside ? city.trafficStops().at("driver").supervisorId
               : audit  ? city.cameraAudits().front().supervisorId
                        : city.referrals().front().investigatorId;
  city.setFrameReader([&](const auto &key, const auto &recording,
                          std::size_t index) -> std::optional<VideoFrame> {
    if (key != id || recording != video || index >= count)
      return std::nullopt;
    VideoFrame frame{width, height, std::vector<std::uint8_t>(bytes)};
    file.seekg(static_cast<std::streamoff>(index * bytes));
    if (!file.read(reinterpret_cast<char *>(frame.rgba.data()), bytes))
      return std::nullopt;
    return frame;
  });
  auto play = [&](const EntityId &caseId, const EntityId &viewer, Tick start) {
    if (!city.openFootage(caseId, viewer, video, start))
      return 4;
    Surface player;
    if (!player.initialize(verify))
      return 5;
    for (std::size_t i = 0; i < count; ++i) {
      auto frame = city.readFootageFrame(caseId, viewer, video, start + 1 + i);
      if (!frame || !player.present(*frame) ||
          !city.confirmFramePresented(caseId, viewer, video, i, start + 1 + i))
        return 6;
    }
    return 0;
  };
  if (int error = play(id, actor, 7))
    return error;
  if (verify) {
    std::cout << count
              << " frames rendered offscreen. No human finding submitted.\n";
    return 0;
  }
  std::cout
      << (roadside
              ? "Grounds for stop [1 supported, 2 contradicted, 3 unclear]: "
          : audit ? "Supervisor review [1 refer to IA, 2 no issue, 3 unclear]: "
                  : "Review result [1 supports, 2 contradicts, 3 unclear]: ");
  std::string result, notes;
  if (!std::getline(std::cin, result) ||
      (result != "1" && result != "2" && result != "3"))
    return 7;
  std::cout << "Review notes: ";
  std::getline(std::cin, notes);
  auto finding = result == "1"   ? VideoFinding::Supports
                 : result == "2" ? VideoFinding::Contradicts
                                 : VideoFinding::Unclear;
  if (!city.recordVideoFinding(id, actor, video, finding, notes, 9 + count))
    return 8;
  if (roadside) {
    auto choice = city.assessStop("driver", actor, 10 + count);
    if (!choice)
      return 8;
    std::cout << "Recommendation: "
              << (*choice == StopDecision::Release ? "release" : "take over")
              << (finding == VideoFinding::Contradicts
                      ? "\nDecision [1 take over, 2 release, 3 release and "
                        "refer to IA]: "
                      : "\nDecision [1 take over, 2 release]: ");
    if (!std::getline(std::cin, result) ||
        (result != "1" && result != "2" &&
         !(result == "3" && finding == VideoFinding::Contradicts)))
      return 7;
    std::cout << "Reason: ";
    std::getline(std::cin, notes);
    if (result == "3") {
      std::cout << "Why do you suspect a deliberate false statement? ";
      std::string basis;
      std::getline(std::cin, basis);
      auto caseId = city.releaseAndReferFalseStop("driver", actor, notes, basis,
                                                  10 + count);
      if (!caseId)
        return 8;
      city.tick(11 + count);
      const auto &referral = city.referrals().back();
      std::cout << "Driver released. " << *caseId << " assigned to "
                << referral.investigatorId << " with both accounts and "
                << referral.clips.front().frameCount
                << " frames awaiting independent review.\n";
      const auto &accounts = city.investigations().at(*caseId).witnesses;
      for (const auto &account : accounts)
        std::cout << account.witnessId << " (tick " << account.recordedAt
                  << "): " << account.account << "\n";
      std::cout << "Allegation: " << referral.allegation
                << "\nPress Enter to review as IA.\n";
      if (!std::getline(std::cin, result))
        return 7;
      const Tick start = 12 + count;
      if (int error = play(*caseId, referral.investigatorId, start))
        return error;
      std::cout << "Deliberately false grounds [1 supported, 2 contradicted, 3 "
                   "unclear]: ";
      if (!std::getline(std::cin, result) ||
          (result != "1" && result != "2" && result != "3"))
        return 7;
      std::cout << "IA findings: ";
      std::getline(std::cin, notes);
      auto assessment = result == "1"   ? VideoFinding::Supports
                        : result == "2" ? VideoFinding::Contradicts
                                        : VideoFinding::Unclear;
      if (!city.recordVideoFinding(*caseId, referral.investigatorId, video,
                                   assessment, notes, start + count + 1) ||
          !city.finishInquiry(*caseId, referral.investigatorId, result == "1",
                              notes, start + count + 2))
        return 8;
      std::cout << *caseId
                << (result == "1" ? " corroborated" : " inconclusive")
                << ". No discipline imposed.\n";
      if (result != "1" || prior.empty())
        return 0;
      Tick now = start + count + 3;
      const auto &investigator = referral.investigatorId;
      if (!city.beginPatternReview(*caseId, investigator, now++))
        return 8;
      const auto &pattern = city.patternReviews().back();
      for (const auto &item : pattern.stops) {
        const auto &archived = city.stopHistory().at(item.archiveIndex);
        std::cout << archived.driverId << " / " << archived.statedReason
                  << "\n";
        file = std::ifstream(prior.at(item.archiveIndex),
                             std::ios::binary | std::ios::ate);
        length = static_cast<std::streamoff>(file.tellg());
        if (length <= 0 || length % bytes) {
          std::cout
              << "Recording missing or incomplete. Logged as unavailable.\n";
          if (!city.noteMissingHistory(item.id, investigator,
                                       "Missing or incomplete file", now++))
            return 8;
          continue;
        }
        count = static_cast<std::size_t>(length / bytes);
        id = archived.mediaKey;
        video = archived.recordingId;
        if (!city.attachFootage(item.id, VideoSource::Body, video,
                                archived.officerId, count, now++))
          return 8;
        if (int error = play(item.id, investigator, now))
          return error;
        now += count + 1;
        std::cout
            << "Same misconduct [1 supported, 2 contradicted, 3 unclear]: ";
        if (!std::getline(std::cin, result) ||
            (result != "1" && result != "2" && result != "3"))
          return 7;
        std::cout << "Evidence notes: ";
        std::getline(std::cin, notes);
        const auto finding = result == "1"   ? VideoFinding::Supports
                             : result == "2" ? VideoFinding::Contradicts
                                             : VideoFinding::Unclear;
        if (!city.recordVideoFinding(item.id, investigator, video, finding,
                                     notes, now++))
          return 8;
      }
      const auto totals = pattern.summary();
      std::cout << "Earlier stops supporting the concern: " << totals.supporting
                << ", contradicting: " << totals.contradicting
                << ", unclear: " << totals.unclear
                << ", unavailable: " << totals.unavailable
                << "\nInvestigator conclusion: ";
      std::getline(std::cin, notes);
      if (!city.finishPatternReview(*caseId, investigator, notes, now))
        return 8;
      std::cout << (totals.repeated() ? "Repeated concern flagged."
                                      : "No repetition established.")
                << " Review closed.\n";
      if (remedies && totals.repeated())
        return reviewRemedies(city, *caseId, now + 1);
      return 0;
    }
    if (!city.decideStop("driver", actor,
                         result == "1" ? StopDecision::TakeOver
                                       : StopDecision::Release,
                         notes, 10 + count))
      return 8;
    const auto &stop = city.trafficStops().at("driver");
    std::cout << (stop.ended ? "Driver released"
                             : "Stop lead: " + stop.officerId)
              << "\n";
    return 0;
  }
  if (audit) {
    const auto &ref = city.cameraAudits().front().referralId;
    std::cout << id << (ref.empty() ? " closed" : " referred to " + ref)
              << "\n";
    return 0;
  }
  if (!city.finishInquiry(id, actor, result == "1", notes, 10 + count))
    return 8;
  std::cout << id << " " << city.referrals().front().findingNotes << "\n";
}
