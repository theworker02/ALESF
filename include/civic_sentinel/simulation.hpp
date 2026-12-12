#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>
namespace civic_sentinel {
using EntityId = std::string;
using Tick = std::uint64_t;
struct Position {
  double x{}, y{};
};
inline double distance(Position a, Position b) {
  return std::hypot(a.x - b.x, a.y - b.y);
}
enum class Service { Police, Fire, Medical };
enum class UnitState { Available, Assigned, OffDuty };
enum class IncidentState { Reported, Active, Resolved };
enum class IncidentKind {
  Disturbance,
  TrafficViolation,
  Collision,
  Fire,
  MedicalEmergency,
  Crime,
  HostageSituation
};
enum class CustodyState {
  Contact,
  Negotiating,
  Surrendered,
  Detained,
  Transporting,
  Booked,
  Released
};
enum class TrafficViolation {
  Speeding,
  RecklessDriving,
  RedLight,
  Collision,
  DUI
};
enum class SuspicionLevel {
  Unaware,
  Curious,
  Observed,
  Investigating,
  Detaining,
  Emergency
};
enum class AnimationCue {
  Observe,
  ApproachVehicle,
  RequestDocuments,
  RadioSupervisor,
  IssueCommands,
  SeekCover,
  EmergencyResponse,
  UseMobileDataTerminal,
  RunPlate,
  FollowVehicle,
  PositionForStop,
  ActivateEmergencyLights
};
enum class DocumentStatus {
  NotRequested,
  Requested,
  Presented,
  Refused,
  Invalid
};
enum class LegalThreshold {
  None,
  Suspicion,
  ReasonableSuspicion,
  ProbableCause,
  Confirmed
};
enum class KnowledgeSource {
  DirectObservation,
  Dispatch,
  Witness,
  AgencyRecord
};
enum class SimulationLod { Full, Reduced, Abstract, Statistical };
enum class RadioChannel { Patrol, Emergency, Investigations, Interagency };
enum class TransmissionPriority { Routine, Priority, Emergency };
enum class TransmissionStatus { Queued, Delivered, Interfered, Rejected };
enum class ApprehensionState {
  Locating,
  ProtectivePosition,
  Commands,
  ComplianceAssessment,
  ControlledExit,
  Restraint,
  Resolved
};
enum class ComplianceSignal {
  None,
  Communicating,
  Stationary,
  Surrendering,
  Resisting,
  ImmediateThreat
};
enum class ResponseState {
  Observation,
  ConsensualContact,
  VerbalDirection,
  Detention,
  ProtectiveReadiness,
  ArmedContainment,
  PhysicalRestraint,
  LessLethal,
  DefensiveLethal,
  Deescalation
};
enum class SirenMode { Off, Wail, Yelp, Priority };
enum class ComplianceOutcome { Comply, Hesitate, Refuse, SeekHelp };
struct Personality {
  double caution = .5, assertiveness = .5, empathy = .5, negotiation = .5,
         experience = .5;
};
struct Jurisdiction {
  Position min{}, max{};
  bool contains(Position p) const {
    return p.x >= min.x && p.x <= max.x && p.y >= min.y && p.y <= max.y;
  }
};
struct AgencyPolicy {
  bool permitsMutualAid = true;
  double mutualAidPenalty = .25;
};
struct Agency {
  EntityId id;
  std::string name;
  Service service = Service::Police;
  Jurisdiction jurisdiction;
  AgencyPolicy policy{};
  size_t personnelLimit{}, vehicleLimit{};
};
struct Officer {
  EntityId id, agencyId;
  std::string name;
  Position position{};
  Personality personality{};
  UnitState state = UnitState::Available;
  bool hasVehicle = true, canTransport = true;
};
struct EncounterMemory {
  EntityId officerId, civilianId;
  Tick recordedAt{};
  std::string summary;
  double trustDelta{};
  bool resultedInCustody{};
};
class IPersistence {
public:
  virtual ~IPersistence() = default;
  virtual void saveEncounter(const EncounterMemory &) = 0;
  virtual std::vector<EncounterMemory>
      encountersFor(std::string_view, std::string_view) const = 0;
};
class InMemoryPersistence : public IPersistence {
  std::vector<EncounterMemory> m_;

public:
  void saveEncounter(const EncounterMemory &m) override { m_.push_back(m); }
  std::vector<EncounterMemory> encountersFor(std::string_view o,
                                             std::string_view c) const override;
};
struct WitnessStatement {
  EntityId witnessId;
  std::string account;
  double reliability = .5;
  Tick recordedAt{};
};
struct Investigation {
  EntityId id, agencyId;
  std::string offense;
  IncidentState state = IncidentState::Reported;
  std::vector<std::string> evidence;
  std::vector<WitnessStatement> witnesses;
  double leadConfidence{};
};
struct Incident {
  EntityId id;
  IncidentKind kind = IncidentKind::Disturbance;
  Position position{};
  unsigned severity = 1;
  Tick reportedAt{};
  IncidentState state = IncidentState::Reported;
  bool requiresPolice = true, requiresFire = false, requiresMedical = false,
       hasHostages = false;
  std::vector<EntityId> assignedOfficerIds;
};
struct DispatchAssignment {
  EntityId incidentId, officerId;
  double score{};
  bool mutualAid{};
};
struct ResponsePlan {
  bool prioritizeDeescalation = true, requestNegotiator = false,
       requestMedical = false, containScene = false;
};
struct CustodyRecord {
  EntityId civilianId, officerId, incidentId;
  CustodyState state = CustodyState::Contact;
  Tick updatedAt{};
};
struct DetectionObservation {
  double visibility = 1., noise = 0., proximity = 0., priorSuspicion = 0.;
  bool restrictedArea = false, hostileAct = false;
};
struct DetectionResult {
  double suspicion{};
  SuspicionLevel level = SuspicionLevel::Unaware;
  AnimationCue cue = AnimationCue::Observe;
};
struct TrafficStop {
  EntityId civilianId, officerId, vehicleId;
  DocumentStatus documents = DocumentStatus::NotRequested;
  bool supervisorRequested = false;
  Tick updatedAt{};
};
struct VehicleObservation {
  EntityId vehicleId, driverId;
  Position position{};
  double speedKph{};
  double postedLimitKph{};
  bool cutOffOfficer = false, unsafeManeuver = false, plateVisible = true,
       plateFlagged = false;
};
struct PlateCheckResult {
  bool plateRead = false, requiresFollowUp = false;
  AnimationCue cue = AnimationCue::UseMobileDataTerminal;
};
struct TrafficEnforcementDecision {
  bool initiateStop = false, followVehicle = false, runPlate = false;
  unsigned severity{};
  std::vector<AnimationCue> cues;
};
struct KnowledgeRecord {
  EntityId observerId, subjectId;
  KnowledgeSource source = KnowledgeSource::DirectObservation;
  std::string claim;
  double confidence{};
  Tick learnedAt{}, expiresAt{};
};
struct ThreatAssessment {
  double score{};
  LegalThreshold threshold = LegalThreshold::None;
  bool immediateDanger = false;
};
struct DecisionTrace {
  Tick at{};
  EntityId actorId;
  std::string decision, reason;
  double confidence{};
};
struct Policy {
  double reasonableSuspicion = .35, probableCause = .7,
         confidenceDecayPerTick = .001;
};
struct VoiceProfile {
  std::string id, style;
  double composure = .5;
};
struct RadioTransmission {
  EntityId id, senderId, recipientId, subjectId;
  RadioChannel channel = RadioChannel::Patrol;
  TransmissionPriority priority = TransmissionPriority::Routine;
  std::string message, claim;
  double confidence = .5, signalQuality = 1.;
  Tick sentAt{};
  TransmissionStatus status = TransmissionStatus::Queued;
};
struct HighRiskEncounter {
  EntityId id, officerId, subjectId, incidentId;
  ApprehensionState state = ApprehensionState::Locating;
  unsigned offenseSeverity{};
  ComplianceSignal compliance = ComplianceSignal::None;
  bool immediateDanger = false;
  Tick updatedAt{};
};
struct ResponseDecision {
  ResponseState state = ResponseState::Observation;
  AnimationCue cue = AnimationCue::Observe;
  bool requestMedical = false;
};
struct IdentityProfile {
  EntityId actorId, actualAgencyId, presentedAgencyId;
  std::string presentedRank;
  bool credentialsValid = false, undercoverAuthorized = false;
};
struct RecognitionResult {
  double confidence{};
  bool identityDisputed = false;
};
struct VehicleInventoryItem {
  EntityId id;
  std::string category, label;
  int quantity{};
};
struct EmergencyVehicle {
  EntityId id, agencyId, assignedActorId;
  bool emergencyCompatible = true, lightsEnabled = false,
       loudspeakerEnabled = false;
  SirenMode siren = SirenMode::Off;
  double equipmentCondition = 1.;
  std::vector<VehicleInventoryItem> inventory;
};
struct AuthorityContext {
  double perceivedAuthority{}, actualAuthorization{}, trust{},
      emotionalStability = .5, danger{}, suspicion{};
};
struct ComplianceDecision {
  ComplianceOutcome outcome = ComplianceOutcome::Hesitate;
  double confidence{};
};
enum class SimulationEventKind {
  IncidentReported,
  KnowledgeShared,
  DispatchAssigned,
  TrafficStopStarted,
  DocumentsSubmitted,
  SupervisorRequested,
  CustodyChanged,
  RadioTransmitted,
  ApprehensionUpdated,
  EmergencyEquipmentChanged
};
struct SimulationEvent {
  SimulationEventKind kind{};
  Tick at{};
  EntityId primaryId, secondaryId;
  std::string detail;
};
using EventSink = std::function<void(const SimulationEvent &)>;
struct SimulationSnapshot {
  static constexpr std::uint32_t currentVersion = 1;
  std::uint32_t version = currentVersion;
  Tick capturedAt{};
  Policy policy{};
  std::vector<Agency> agencies;
  std::vector<Officer> officers;
  std::vector<Incident> incidents;
  std::vector<Investigation> investigations;
  std::vector<CustodyRecord> custody;
  std::vector<TrafficStop> trafficStops;
  std::vector<KnowledgeRecord> knowledge;
  std::vector<RadioTransmission> radioHistory;
  std::vector<HighRiskEncounter> apprehensions;
  std::vector<IdentityProfile> identities;
  std::vector<EmergencyVehicle> vehicles;
};
class Simulation {
  IPersistence &p_;
  Policy policy_{};
  std::unordered_map<EntityId, Agency> a_;
  std::unordered_map<EntityId, Officer> o_;
  std::unordered_map<EntityId, Incident> i_;
  std::unordered_map<EntityId, Investigation> v_;
  std::unordered_map<EntityId, CustodyRecord> c_;
  std::unordered_map<EntityId, TrafficStop> t_;
  std::unordered_map<EntityId, std::vector<KnowledgeRecord>> k_;
  std::unordered_map<EntityId, HighRiskEncounter> h_;
  std::unordered_map<EntityId, IdentityProfile> identity_;
  std::unordered_map<EntityId, EmergencyVehicle> vehicle_;
  std::vector<RadioTransmission> radio_;
  std::vector<DecisionTrace> trace_;
  std::vector<EventSink> sinks_;
  void emit(SimulationEvent);

public:
  explicit Simulation(IPersistence &p) : p_(p) {}
  void setPolicy(Policy x);
  const Policy &policy() const { return policy_; }
  void subscribe(EventSink);
  SimulationSnapshot snapshot(Tick) const;
  bool restore(const SimulationSnapshot &);
  bool addAgency(Agency);
  bool addOfficer(Officer);
  bool addIdentity(IdentityProfile);
  bool addVehicle(EmergencyVehicle);
  bool setEmergencyLights(std::string_view, std::string_view, bool, Tick);
  bool setSiren(std::string_view, std::string_view, SirenMode, Tick);
  RecognitionResult recognize(const Officer &, const IdentityProfile &,
                              double) const;
  ComplianceDecision evaluateCompliance(AuthorityContext) const;
  bool reportIncident(Incident);
  bool openInvestigation(Investigation);
  bool recordWitness(EntityId, WitnessStatement);
  bool addEvidence(EntityId, std::string, double = 1);
  bool recordEncounter(EncounterMemory);
  std::vector<EncounterMemory> memoriesFor(std::string_view,
                                           std::string_view) const;
  bool shareKnowledge(KnowledgeRecord);
  std::vector<KnowledgeRecord> knowledgeFor(std::string_view, std::string_view,
                                            Tick) const;
  ThreatAssessment assessThreat(std::string_view, std::string_view, Tick) const;
  bool allows(LegalThreshold, LegalThreshold) const;
  bool shouldUpdate(SimulationLod, Tick) const;
  bool transmitRadio(RadioTransmission);
  const std::vector<RadioTransmission> &radioHistory() const { return radio_; }
  bool beginApprehension(HighRiskEncounter);
  std::optional<ResponseDecision>
  updateApprehension(std::string_view, ComplianceSignal, bool, Tick);
  const auto &apprehensions() const { return h_; }
  const std::vector<DecisionTrace> &decisionTrace() const { return trace_; }
  std::optional<Incident> reportTrafficObservation(EntityId, Position,
                                                   TrafficViolation,
                                                   Tick) const;
  std::vector<DispatchAssignment> dispatch(Tick);
  ResponsePlan planResponse(const Incident &, const Officer &) const;
  DetectionResult assessDetection(const Officer &,
                                  const DetectionObservation &) const;
  PlateCheckResult checkPlate(const VehicleObservation &) const;
  TrafficEnforcementDecision
  assessTrafficViolation(const Officer &, const VehicleObservation &) const;
  bool startTrafficStop(TrafficStop);
  bool submitDocuments(std::string_view, DocumentStatus, Tick);
  std::optional<EntityId> requestSupervisor(std::string_view, Tick);
  bool beginCustody(CustodyRecord);
  bool transitionCustody(std::string_view, CustodyState, Tick);
  void tick(Tick);
  const auto &investigations() const { return v_; }
  const auto &custodyRecords() const { return c_; }
  const auto &trafficStops() const { return t_; }
  const auto &vehicles() const { return vehicle_; }
};
} // namespace civic_sentinel
