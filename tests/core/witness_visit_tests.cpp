#include "civic_sentinel/simulation.hpp"
#include <cassert>
#include <limits>
using namespace civic_sentinel;
int main() {
  InMemoryPersistence db;
  Simulation s(db);
  assert(s.addAgency({"pd", "Central", Service::Police, {{0, 0}, {500, 500}}}));
  assert(
      s.addAgency({"other", "Other", Service::Police, {{0, 0}, {500, 500}}}));
  assert(s.addOfficer({"lead", "pd", "Patrol", {1, 0}}));
  assert(s.addOfficer({"peer", "pd", "Patrol", {300, 0}}));
  assert(s.addOfficer({"outside", "other", "Other", {50, 0}}));
  assert(s.openInvestigation({"theft", "pd", "Theft"}));
  assert(!s.scheduleWitnessVisit("home", "missing", "w", VisitPlace::Home,
                                 {50, 0}, 10));
  assert(s.scheduleWitnessVisit("home", "theft", "w", VisitPlace::Home, {50, 0},
                                10));
  assert(!s.scheduleWitnessVisit("copy", "theft", "w", VisitPlace::Home,
                                 {50, 0}, 10));
  assert(s.dispatch(9).empty());
  assert(s.dispatch(10).at(0).officerId == "lead");
  WitnessContact w;
  w.account = "It was a red van.";
  assert(!s.interviewWitness("home", "lead", w, 11));
  assert(!s.updateTravel({"home", "lead", TravelEvent::Arrived, {1, 0}, 12}));
  assert(s.updateTravel({"home", "lead", TravelEvent::Arrived, {50, 0}, 13}));
  assert(!s.resolveIncident("home", 13));
  assert(!s.interviewWitness("home", "peer", w, 14));
  auto saved = s.snapshot(13);
  WitnessContact preference;
  preference.choice=WitnessChoice::Later;
  preference.futurePreference=PromptMedium::Text;
  assert(s.interviewWitness("home","lead",preference,14)==VisitOutcome::Reschedule);
  assert(s.scheduleWitnessVisit("again","theft","w",VisitPlace::Home,{50,0},15));
  assert(s.suggestedMedium("again")==PromptMedium::Text);
  assert(s.dispatch(15).at(0).officerId=="lead");
  assert(s.updateTravel({"again","lead",TravelEvent::Arrived,{50,0},16}));
  assert(s.requestInterviewSupport("again","lead","",PromptMedium::Visual,16));
  assert(s.suggestedMedium("again")==PromptMedium::Visual);
  preference.choice=WitnessChoice::Decline;
  assert(s.interviewWitness("again","lead",preference,17)==VisitOutcome::Declined);
  assert(s.investigations().at("theft").witnesses.empty());
  assert(s.restore(saved));
  assert(!s.requestInterviewSupport("home", "peer", "es", PromptMedium::Text, 13));
  assert(s.requestInterviewSupport("home", "lead", "es", PromptMedium::Text, 14));
  assert(!s.cancelWitnessVisit("home",13));
  assert(s.restore(s.snapshot(14)));
  auto reply = w;
  reply.interpretedLanguage = "fr";
  reply.provider = "service";
  assert(s.interviewWitness("home","lead",reply,14) == VisitOutcome::NeedsInterpreter);
  reply.interpretedLanguage = "es";
  assert(s.interviewWitness("home","lead",reply,15) == VisitOutcome::NeedsAccessiblePrompt);
  reply.deliveredMedium = PromptMedium::Text;
  assert(s.interviewWitness("home","lead",reply,16) == VisitOutcome::NeedsAccessiblePrompt);
  reply.provider.clear();
  reply.comprehensionConfirmed = true;
  assert(s.interviewWitness("home","lead",reply,17) == VisitOutcome::NeedsInterpreter);
  assert(s.investigations().at("theft").witnesses.empty());
  assert(s.incidents().at("home").visit->outcome == VisitOutcome::Pending);
  reply.provider = "replacement";
  assert(s.interviewWitness("home","lead",reply,18) == VisitOutcome::Statement);
  assert(s.restore(s.snapshot(18)));
  assert(s.restore(saved));
  w.reliability = std::numeric_limits<double>::quiet_NaN();
  assert(!s.interviewWitness("home", "lead", w, 14));
  w.reliability = .8;
  auto check = [&](WitnessContact c, VisitOutcome outcome) {
    assert(s.interviewWitness("home", "lead", c, 14) == outcome);
    assert(s.investigations().at("theft").witnesses.empty());
    assert(s.knowledgeFor("lead", "theft", 14).empty());
    assert(s.officers().at("lead").state == UnitState::Available);
    assert(s.restore(s.snapshot(14)));
    assert(s.restore(saved));
  };
  auto alternative = w;
  alternative.present = false;
  check(alternative, VisitOutcome::Absent);
  alternative = w;
  alternative.interpreterNeeded = true;
  check(alternative, VisitOutcome::NeedsInterpreter);
  alternative = w;
  alternative.privateSetting = false;
  check(alternative, VisitOutcome::NeedsPrivacy);
  alternative = w;
  alternative.distress = .9;
  check(alternative, VisitOutcome::Reschedule);
  alternative = w;
  alternative.choice = WitnessChoice::Decline;
  check(alternative, VisitOutcome::Declined);
  check({}, VisitOutcome::NoRecall);
  assert(s.interviewWitness("home", "lead", w, 14) == VisitOutcome::Statement);
  assert(!s.interviewWitness("home", "lead", w, 14));
  assert(s.knowledgeFor("lead", "theft", 14).size() == 1);
  assert(s.knowledgeFor("peer", "theft", 14).empty());
  assert(s.assessThreat("lead", "theft", 14).threshold == LegalThreshold::None);
  assert(s.scheduleWitnessVisit("follow", "theft", "w", VisitPlace::Station,
                                {55, 0}, 30));
  assert(s.dispatch(30).at(0).officerId == "lead");
  assert(s.updateTravel({"follow", "lead", TravelEvent::Arrived, {55, 0}, 31}));
  w.account = "I remember a blue van now.";
  w.reliability = .5;
  w.willingness = .37;
  assert(s.interviewWitness("follow", "lead", w, 32) == VisitOutcome::Revised);
  assert(s.restore(s.snapshot(32)));
  const auto &file = s.investigations().at("theft");
  assert(file.witnesses.size() == 2 &&
         file.witnesses[0].account == "It was a red van.");
  assert(file.leadConfidence == .5);
  auto bad = s.snapshot(32);
  bad.incidents.front().visit->statement = 99;
  assert(!s.restore(bad));
  assert(s.scheduleWitnessVisit("office", "theft", "w", VisitPlace::Workplace,
                                {50, 0}, 40));
  assert(s.dispatch(40).size() == 1);
  assert(s.cancelWitnessVisit("office", 41));
  assert(s.restore(s.snapshot(41)));
}
