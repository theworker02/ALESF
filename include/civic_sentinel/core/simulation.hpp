#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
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
enum class Service { Police, Fire, Medical, Towing };
enum class UnitState { Available, Assigned, OffDuty, OutOfService, TrafficStop };
enum class ResponsePhase { EnRoute, Delayed, OnScene };
enum class TravelEvent { Congestion, RoadClosure, Arrived, Collision, Breakdown, OfficerDown };

// Optional per-call procedure. A zero interval disables periodic checks.
struct OfficerSafetyPolicy {
  bool requirePair = false;
  Tick interval{}, retryInterval{};
  unsigned attempts = 3;
  EntityId radioRecipient{};
};

struct StatusCheck {
  Tick since{};
  unsigned attempts{};
  bool overdue{};
};

struct ResponseProgress {
  EntityId incidentId;
  ResponsePhase phase = ResponsePhase::EnRoute;
  Tick updatedAt{}, blockedUntil{};
  StatusCheck check{};
};

// Positions and times come from the host's movement and physics systems.
struct TravelUpdate {
  EntityId incidentId, officerId;
  TravelEvent event{};
  Position position{};
  Tick at{}, delay{};
  EntityId recoveryId{}, vehicleId{};
  bool injured = false;
};
enum class IncidentState { Reported, Active, Resolved };
enum class IncidentKind {
  Disturbance,
  TrafficViolation,
  Collision,
  Fire,
  MedicalEmergency,
  Crime,
  HostageSituation,
  Breakdown,
  OfficerDown,
  BusinessPanic,
  OfficerDistress,
  WitnessVisit
};
enum class BusinessKind { Restaurant, Store, Other };
struct Business {
  EntityId id;
  BusinessKind kind{};
  Position position{};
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
  ActivateEmergencyLights,
  VehicleContainment,
  RequestVehicleExit,
  BeginFootPursuit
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
  AgencyRecord,
  PlateSighting,
  WitnessInterview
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
enum class PursuitAction {
  Monitor,
  Follow,
  CoordinateContainment,
  RequestSupervisor,
  DeploySpikeStrip
};
enum class VehicleGrapplerState {
  Ready,
  Attached,
  ExitRequested,
  OccupantExited,
  Released
};
enum class VehicleGrapplerSignal {
  AttachmentConfirmed,
  RequestControlledExit,
  OccupantExited,
  AttachmentReleased,
  OccupantEscapedOnFoot
};
enum class SirenMode { Off, Wail, Yelp, Priority };
enum class ComplianceOutcome { Comply, Hesitate, Refuse, SeekHelp };
enum class PoliceRank {
  Trainee, Apprentice, Probationary, PoliceOfficer, Corporal = PoliceOfficer,
  SeniorCorporal, Sergeant, Lieutenant, Captain, Major, DeputyChief,
  AssistantChief, ExecutiveAssistantChief, Chief
};
enum class Demeanor { Professional, Serious, Humorous, Friendly };
enum class DutyActivity { Patrol, Idle, NeglectingDuty };
enum class Misconduct { DutyNeglect, BribeAccepted, ExcessiveForce, FalseReport,
                        CameraDeactivation, CivilianComplaint, SupervisorObservation };
enum class CameraView { None, Obstructed, ExchangeVisible, SupportsAllegation = ExchangeVisible };
enum class VideoSource { Body, Dash, Security, Civilian };
enum class VideoFinding { Unavailable, Unclear, Supports, Contradicts };
struct VideoFrame {
  unsigned width{}, height{};
  std::vector<std::uint8_t> rgba;
};
// Host decodes a case-specific, immutable clip. Frame numbers start at zero.
using FrameReader = std::function<std::optional<VideoFrame>(
    const EntityId &, const EntityId &, std::size_t)>;
struct RecordingInterval {
  EntityId recordingId, officerId;
  Tick start{}, end{};
};
struct BribeObservation {
  EntityId officerId;
  double witnessConfidence{}; // Zero means no personal observation.
  CameraView view{};
};
enum class ReviewStage { AuditOnly, AwaitingSupervisor, AwaitingInvestigator,
                         Reviewing, Corroborated, Inconclusive };
struct BodyCameraClip {
  EntityId recordingId, wearerId;
  Tick startedAt{};
  CameraView view{};
  std::optional<Tick> reviewedAt{};
  CameraView reviewedView{};
  bool requiresPlayback = false;
  VideoSource source{};
  std::size_t frameCount{}, framesRead{};
  std::optional<Tick> openedAt{};
  Tick lastFrameAt{};
  bool awaitingPresentation{};
  std::optional<VideoFinding> finding{};
  std::string notes{};
};
struct CameraAudit {
  EntityId id, supervisorId, referralId;
  BodyCameraClip clip;
  Tick selectedAt{}, updatedAt{};
};
// A media adapter can defer while playback loads, or report missing footage
// with CameraView::None. It cannot improve the original capture.
using FootageReviewer = std::function<std::optional<CameraView>(
    const EntityId &caseId, const EntityId &investigatorId,
    const BodyCameraClip &clip, Tick eventTick)>;
// The original statements live in Investigation::witnesses. The source key
// identifies the frozen segment even after a later stop replaces this one.
struct StopReferralSource {
  EntityId reviewId;
  Tick reviewedAt{}, referredAt{};
  std::string footageNotes, releaseReason;
};
struct ConductReferral {
  EntityId officerId, civilianId;
  Misconduct reason{};
  Tick at{};
  ReviewStage stage{};
  Tick updatedAt{};
  EntityId caseId{}, supervisorId{}, investigatorId{};
  std::vector<BribeObservation> witnesses{};
  std::vector<BodyCameraClip> clips{};
  std::string allegation{}, record{}, findingNotes{};
  EntityId incidentId{};
  bool recordSupports{};
  std::optional<StopReferralSource> stopSource{};
};
struct Personality {
  double caution = .5, assertiveness = .5, empathy = .5, negotiation = .5,
         experience = .5;
  Demeanor demeanor = Demeanor::Professional;
  bool neglectsDuty = false, corrupt = false;
  Tick idleInterval{}, idleDuration{};
};
struct Jurisdiction {
  Position min{}, max{};
  bool contains(Position p) const {
    return p.x >= min.x && p.x <= max.x && p.y >= min.y && p.y <= max.y;
  }
};
enum class DisciplineAction { NotSustained, Suspension, Demotion, Termination };
struct DisciplinePolicy {
  Tick suspensionTicks = 120;
  unsigned demoteAt = 2, terminateAt = 3;
};
enum class AppealStatus { None, Pending, Upheld, Overturned };
struct DisciplineRecord {
  EntityId caseId, commanderId;
  DisciplineAction action{};
  Tick decidedAt{}, suspensionUntil{};
  unsigned priorSustained{};
  PoliceRank previousRank{}, resultingRank{};
  bool hadSupervisorFlag{}, wasAvailable{};
  AppealStatus appeal{};
  Tick filedAt{}, resolvedAt{};
  EntityId appealOfficer{};
  std::string grounds{}, ruling{};
  std::string patternReason{};
};
struct AgencyPolicy {
  bool permitsMutualAid = true;
  double mutualAidPenalty = .25;
  bool allowNoiseCustody = false;
  bool allowViolenceCustody = true;
  // 6 disables stop diversion. Severity ranges from 1 to 5.
  unsigned stopDiversionSeverity = 4;
  DisciplinePolicy discipline{};
  bool simulateBribeReview = false;
  bool autoRecord = true;
  unsigned auditPercent = 10;
  std::uint64_t auditSeed = 1;
};
struct Agency {
  EntityId id;
  std::string name;
  Service service = Service::Police;
  Jurisdiction jurisdiction;
  AgencyPolicy policy{};
  size_t personnelLimit{}, vehicleLimit{};
};
enum class LayoffReason { FundingCut, Reorganization, ReducedWork };
struct LayoffRecord {
  EntityId commander;
  LayoffReason reason{};
  Tick effectiveAt{};
  EntityId recalledBy{};
  Tick recalledAt{};
};
struct Officer {
  EntityId id, agencyId;
  std::string name;
  Position position{};
  Personality personality{};
  UnitState state = UnitState::Available;
  bool hasVehicle = true, canTransport = true;
  std::optional<ResponseProgress> response{};
  EntityId awaitingRecovery{};
  bool supervisor = false;
  EntityId distressId{};
  PoliceRank rank = PoliceRank::PoliceOfficer;
  DutyActivity activity = DutyActivity::Patrol;
  Tick resumePatrolAt{};
  Tick nextIdleAt{};
  bool internalAffairs = false;
  EntityId recordingId{};
  Tick recordingSince{};
  std::vector<DisciplineRecord> discipline{};
  Tick suspendedUntil{};
  bool terminated{}, inCustody{}, resumeAfterRestriction{};
  bool autoRecording{};
  EntityId pursuitIncident{};
  Tick pursuitStarted{};
  bool trafficReviewAuthority = false;
  std::vector<LayoffRecord> layoffs{};
  std::unordered_map<EntityId, double> coverSuspicion{};
  bool laidOff() const { return !layoffs.empty() && layoffs.back().recalledBy.empty(); }
  bool restricted() const { return suspendedUntil || terminated || inCustody || laidOff(); }
  bool canSupervise() const { return !restricted() && (supervisor || rank >= PoliceRank::Sergeant); }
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
enum class Conduct { Peaceful, LoudSpeech, UnreasonableNoise, PublicFight, Assault };
enum class Disposition { NoAction, Investigate, RequestQuiet, Warn, Cite, CustodyEligible };
struct ConductReport {
  EntityId officerId, subjectId;
  Tick at{};
  Conduct conduct{};
  KnowledgeSource source = KnowledgeSource::DirectObservation;
  double confidence{};
  // Host confirms context, identity, intent and applicable exceptions.
  bool elementsVerified = false;
};
struct ConductReview {
  ConductReport report;
  Disposition outcome{};
};
enum class StopRisk { None, VisibleWeapon, ViolentThreat, RecentPursuit };
enum class FollowPhase { Following, Signaled, ExitOrdered, Exited, Clear };
struct VehicleFollow {
  EntityId lead, vehicle, driver, investigation, plate;
  Tick updatedAt{}, expiresAt{};
  double range{};
  FollowPhase phase = FollowPhase::Following;
  StopRisk risk = StopRisk::None;
  std::vector<EntityId> occupants{};
  std::size_t current{};
  EntityId encounter{};
};
enum class FlightState { Reported, Pursuing, LostSight, Surrendered, CalledOff };
struct OccupantFlight {
  EntityId person, pursuer{};
  Position lastSeen{};
  Tick seenAt{}, updatedAt{};
  FlightState state = FlightState::Reported;
};
enum class VisitPlace { Scene, Home, Workplace, Station };
enum class WitnessChoice { Automatic, Speak, Decline, Later };
enum class VisitOutcome { Pending, Absent, Declined, Reschedule, NeedsPrivacy,
                          NeedsInterpreter, NoRecall, Statement, Revised, Cancelled };
struct WitnessContact {
  bool present = true, privateSetting = true, interpreterNeeded = false;
  WitnessChoice choice = WitnessChoice::Automatic;
  double willingness = .65, distress = 0, reliability = .7;
  std::string account{};
};
struct WitnessVisit {
  EntityId investigation, witness;
  VisitPlace place{};
  VisitOutcome outcome{};
  EntityId interviewer{};
  Tick contactedAt{};
  std::optional<std::size_t> statement{};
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
  bool requiresTow = false;
  EntityId parentIncidentId{}, disabledUnitId{}, disabledVehicleId{};
  Tick resolvedAt{};
  OfficerSafetyPolicy safety{};
  bool coverRequested = false, waitingForCover = false;
  std::vector<ConductReview> reviews{};
  EntityId panicSource{};
  bool verifiedFalseAlarm = false;
  bool queueAged = false;
  std::vector<EntityId> abandonedBy{};
  EntityId warrantId{}, reviewCaseId{};
  std::optional<VehicleFollow> follow{};
  std::vector<OccupantFlight> flights{};
  std::optional<WitnessVisit> visit{};
};
struct DispatchAssignment {
  EntityId incidentId, officerId;
  double score{};
  bool mutualAid{};
  double travelCost{};
};
// Pure host query. nullopt means no usable route. Without a provider
// dispatch uses straight-line distance in the game's world units.
using RouteCost = std::function<std::optional<double>(const Officer &, const Incident &, Tick)>;
struct ResponsePlan {
  bool prioritizeDeescalation = true, requestNegotiator = false,
       requestMedical = false, containScene = false;
};
struct CustodyRecord {
  EntityId civilianId, officerId, incidentId;
  CustodyState state = CustodyState::Contact;
  Tick updatedAt{};
  EntityId warrantId{}, reviewCaseId{};
  EntityId trafficArrestId{};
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
enum class StopGrounds { Supports, Disputes, Unsure, Declined };
enum class StopDecision { TakeOver, Release };
struct StopAccount {
  StopGrounds grounds{};
  std::string statement;
  Tick at{};
};
struct StopReview {
  EntityId id, originalOfficer, linkedIncident;
  Tick arrivedAt{};
  std::optional<StopAccount> driver, officer;
  BodyCameraClip clip;
  std::string missingReason;
  std::optional<Tick> takeoverAt, releasedAt;
  std::string takeoverReason, releaseReason;
  EntityId referralId{};
};
struct TrafficStop {
  EntityId civilianId, officerId, vehicleId;
  DocumentStatus documents = DocumentStatus::NotRequested;
  bool supervisorRequested = false;
  Tick updatedAt{};
  bool safeToRelease = true;
  bool ended = false;
  EntityId divertedTo{}, supervisorId{};
  bool supervisorArrived = false;
  Tick startedAt{};
  EntityId initialRecording{};
  std::optional<StopReview> review{};
  std::string statedReason{};
  std::vector<EntityId> trafficCaseIds{};
};
enum class TrafficAction { Citation, Arrest };
enum class TrafficCaseState { Recorded, Reopened, Upheld, Dismissed };
using Credits = std::uint64_t;
struct FinePayment {
  EntityId receipt;
  Credits amount{};
  Tick at{};
};
struct DismissalNotice {
  EntityId caseId;
  TrafficAction action{};
  Tick at{};
  Credits refunded{};
  bool read{};
  std::string ruling;
};
struct TrafficCase {
  EntityId id, driverId, officerId, custodyIncident{};
  EntityId investigationId{};
  TrafficAction action{};
  std::string grounds;
  Tick issuedAt{};
  TrafficCaseState state = TrafficCaseState::Recorded;
  EntityId patternId{}, investigatorId{}, reviewerId{};
  Tick reopenedAt{}, decidedAt{};
  std::string reviewReason{}, ruling{};
  std::optional<CustodyRecord> archivedCustody{};
  Credits fine{};
  std::vector<FinePayment> payments{};
  bool noticeRead{};
  Credits paid() const;
  Credits outstanding() const;
  Credits refunded() const;
};
struct ArchivedStop {
  EntityId id, officerId, driverId, vehicleId, recordingId, mediaKey;
  Tick startedAt{}, endedAt{};
  std::string statedReason;
  DocumentStatus documents{};
  std::optional<StopAccount> driver, officer;
  std::size_t frameCount{};
  std::vector<EntityId> trafficCaseIds{};
};
struct HistoricalReview {
  EntityId id;
  std::size_t archiveIndex{};
  BodyCameraClip clip;
  std::string missingReason;
};
struct PatternSummary {
  std::size_t pending{}, supporting{}, contradicting{}, unclear{}, unavailable{};
  bool repeated() const { return supporting > 0; }
};
struct StopPatternReview {
  EntityId caseId, investigatorId, officerId;
  Tick startedAt{}, updatedAt{};
  std::vector<HistoricalReview> stops;
  std::optional<Tick> completedAt;
  std::string notes;
  PatternSummary summary() const;
};
struct VehicleObservation {
  EntityId vehicleId, driverId;
  Position position{};
  double speedKph{};
  double postedLimitKph{};
  bool cutOffOfficer = false, unsafeManeuver = false, plateVisible = true,
       plateFlagged = false;
};
struct CameraSite {
  EntityId id, agencyId;
  Position position{};
  double radius = 50;
  bool readsPlates = false;
  Tick retention = 300;
  std::size_t capacity = 128;
};
struct CameraSighting {
  EntityId clipId, plate, investigationId, verifiedBy;
  Tick at{}, verifiedAt{};
  double confidence{};
};
struct CameraPuzzle {
  EntityId actor;
  std::vector<unsigned> symbols;
  Tick expiresAt{};
};
struct CameraState {
  CameraSite site;
  std::vector<CameraSighting> sightings;
  CameraPuzzle puzzle;
  EntityId guest;
  Tick accessUntil{}, offlineUntil{}, retryAt{}, updatedAt{};
};
struct VehicleDescription {
  std::string make, model, color;
  bool operator==(const VehicleDescription &) const = default;
};
struct StolenVehicle {
  VehicleDescription description;
  double alertRadius = 1000;
  double observationRange = 50;
  bool valid() const;
};
struct PlateWatch {
  EntityId agencyId, plate, investigationId;
  Tick issuedAt{}, expiresAt{};
  std::optional<StolenVehicle> stolen{};
};
struct CityCameraNetwork {
  std::unordered_map<EntityId, CameraState> sites;
  std::vector<PlateWatch> watches;
  Tick clock{};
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
  struct PursuitSettings {
    bool permitTireTargeting = false;
    bool permitSpikeStrips = true;
    bool permitVehicleGrapplers = true;
  } pursuit{};
};
struct VoiceProfile {
  std::string id, style;
  double composure = .5;
};
struct StolenVehicleAlert {
  EntityId siteId, clipId, investigationId;
  Position location;
  VehicleDescription description;
  Tick expiresAt{};
  bool closed{};
};
struct RadioTransmission {
  EntityId id, senderId, recipientId, subjectId;
  RadioChannel channel = RadioChannel::Patrol;
  TransmissionPriority priority = TransmissionPriority::Routine;
  std::string message, claim;
  double confidence = .5, signalQuality = 1.;
  Tick sentAt{};
  TransmissionStatus status = TransmissionStatus::Queued;
  // Explicit acknowledgement. Ordinary radio traffic never clears a check.
  EntityId statusForIncident{};
  EntityId distressIncident{};
  std::optional<StolenVehicleAlert> stolenAlert{};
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
  // Only an observed direct attack on an officer may set this true.
  bool defensiveFireAuthorized = false;
};
// Host-observed facts only. The framework does not infer a violent act from an
// offense, flight, resistance, or a high incident severity.
struct EncounterThreat {
  bool officerAttacked = false;
  bool activeThreatToOthers = false;
};
struct PursuitContext {
  EntityId incidentId, officerId;
  bool vehicleCannotBeSafelyStopped = false;
  bool activeThreatToOthers = false;
  bool safeDeploymentWindow = false;
  bool supervisorAvailable = false;
  // A host-controlled seed lets replay systems preserve interaction variety.
  std::uint64_t variationSeed{};
};
struct PursuitDecision {
  PursuitAction action = PursuitAction::Monitor;
  bool defensiveFireAuthorized = false;
  bool tireTargetingAuthorized = false;
  bool spikeStripAuthorized = false;
  std::string rationale;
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
struct VehicleClaimObservation {
  EntityId observerId, actorId, vehicleId;
  Tick at{};
  double visibility = 1., familiarity = 0.;
  bool bodyStyleMismatch = false, equipmentVisible = false, recordsChecked = false;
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
  // A fictional, host-implemented vehicle restraint device. The core does not
  // simulate its mechanics, force, or attachment geometry.
  bool grapplerInstalled = false;
  bool grapplerOperational = true;
  bool immobilized = false;
};
struct VehicleGrapplerSession {
  EntityId id, officerVehicleId, subjectVehicleId, officerId, subjectId,
      incidentId;
  VehicleGrapplerState state = VehicleGrapplerState::Ready;
  bool hostConfirmedSafe = false;
  Tick updatedAt{};
};
struct VehicleGrapplerDecision {
  VehicleGrapplerState state = VehicleGrapplerState::Ready;
  AnimationCue cue = AnimationCue::Observe;
  bool restrictVehicleMovement = false;
  bool requestControlledExit = false;
  bool beginFootPursuit = false;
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
  EmergencyEquipmentChanged,
  VehicleGrapplerUpdated,
  ResponseDelayed,
  ResponseResumed,
  ResponseArrived,
  ResponseInterrupted,
  RecoveryRequested,
  IncidentResolved,
  UnitRestored,
  CoverRequested,
  CoverUnavailable,
  CoverAssigned,
  StatusCheckRequested,
  StatusCheckOverdue,
  StatusConfirmed,
  OfficerDownReported,
  ConductReviewed,
  PanicActivated,
  PanicCleared,
  TrafficStopEnded,
  DutyChanged,
  ConductReferred,
  OfficerDialogue,
  IdentityChallenged,
  AuthorityClaimed,
  BodyCameraStarted,
  BodyCameraStopped,
  MisconductWitnessed,
  MisconductReported,
  InternalAffairsAssigned,
  FootagePreserved,
  FootageReviewed,
  InternalAffairsFinding,
  DisciplineDecided,
  SuspensionExpired,
  OfficerArrested,
  ComplaintReceived, FootageOpened, AppealFiled, AppealResolved,
  AuditSelected, AuditAssigned, AuditCompleted,
  TrafficSupervisorAssigned, TrafficSupervisorArrived,
  StopAccountHeard, StopFootageMissing, StopTakenOver, DriverReleased,
  StopArchived, PatternReviewAvailable, PatternReviewStarted, PatternReviewCompleted,
  CitationIssued, TrafficArrestRecorded, TrafficCaseReopened, TrafficCaseUpheld,
  CitationDismissed, ArrestInvalidated, FinePaid, FineRefunded, RecordCleared,
  DismissalNotified, PlateMatchPending, PlateMatchVerified, CameraAccessGranted,
  CameraTamperAlert, CameraOffline, StolenVehicleAlerted, VehicleDescriptionMismatch,
  StolenVehicleVerified, PlateWatchCleared, VehicleFollowStarted,
  HighRiskStopSignaled, OccupantExitOrdered, OccupantSecured, VehicleCleared,
  VehicleFollowCancelled, OccupantFled, FootPursuitStarted, FootPursuitEnded,
  VisitScheduled, WitnessDialogue, WitnessVisitCompleted, OfficerLaidOff, OfficerRecalled
};
struct SimulationEvent {
  SimulationEventKind kind{};
  Tick at{};
  EntityId primaryId, secondaryId;
  std::string detail;
};
using EventSink = std::function<void(const SimulationEvent &)>;
struct SimulationSnapshot {
  static constexpr std::uint32_t currentVersion = 20;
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
  std::vector<VehicleGrapplerSession> grapplerSessions;
  std::vector<Business> businesses;
  std::vector<ConductReferral> referrals;
  std::vector<RecordingInterval> recordings;
  std::vector<CameraAudit> audits;
  std::vector<ArchivedStop> stopHistory;
  std::vector<StopPatternReview> patternReviews;
  std::unordered_map<EntityId, TrafficCase> trafficCases;
  std::unordered_map<EntityId, Credits> openingBalances;
  CityCameraNetwork cityCameras;
};
class Simulation {
  friend class OfficerShift;
  IPersistence &p_;
  Policy policy_{};
  std::unordered_map<EntityId, Agency> a_;
  std::unordered_map<EntityId, Officer> o_;
  std::unordered_map<EntityId, Incident> i_;
  std::unordered_map<EntityId, Investigation> v_;
  std::unordered_map<EntityId, CustodyRecord> c_;
  std::unordered_map<EntityId, TrafficStop> t_;
  std::unordered_map<EntityId, Business> businesses_;
  std::unordered_map<EntityId, std::vector<KnowledgeRecord>> k_;
  std::unordered_map<EntityId, HighRiskEncounter> h_;
  std::unordered_map<EntityId, IdentityProfile> identity_;
  std::unordered_map<EntityId, EmergencyVehicle> vehicle_;
  std::unordered_map<EntityId, VehicleGrapplerSession> grappler_;
  std::vector<RadioTransmission> radio_;
  std::vector<DecisionTrace> trace_;
  std::vector<ConductReferral> referrals_;
  std::vector<std::size_t> pendingReviews_;
  FootageReviewer footageReviewer_;
  FrameReader frameReader_;
  std::vector<RecordingInterval> recordings_;
  std::vector<CameraAudit> audits_;
  std::vector<ArchivedStop> history_;
  std::vector<StopPatternReview> patterns_;
  std::unordered_map<EntityId, TrafficCase> trafficCases_;
  std::unordered_map<EntityId, Credits> balances_;
  CityCameraNetwork cameras_;
  bool validatePayments() const;
  bool validateCameras() const;
  bool validateAlerts() const;
  void alertPatrol(const CameraSite &, const CameraSighting &, const PlateWatch &);
  bool eligiblePatrol(const Officer &, const EntityId &agency) const;
  const PlateWatch *liveAlert(const RadioTransmission &, Tick) const;
  bool canStartStop(const TrafficStop &) const;
  void activateStop(TrafficStop, bool deferDocuments = false);
  bool verifyStolen(const EntityId &, const EntityId &, const VehicleObservation &,
                    const EntityId &, const VehicleDescription &, Tick, bool follow);
  bool validateFollows() const;
  void expireFollows(Tick);
  Incident *activeFollow(const EntityId &, Tick, bool needCover);
  void orderExit(Incident &, Tick);
  void advanceExit(Incident &, Tick);
  bool validateFlights(const Incident &) const;
  bool validateVisit(const Incident &) const;
  void closeFlights(Incident &, Tick);
  void confirmSighting(CameraState &, CameraSighting &, const PlateWatch &,
                       const EntityId &, Tick);
  void expireCameras(Tick);
  const StopPatternReview *completedPattern(const EntityId &, Tick) const;
  bool validateRemedies() const;
  std::optional<DisciplineAction> applyDiscipline(const EntityId &, const EntityId &,
                                                   bool, Tick, std::string);
  void archiveStop(const TrafficStop &);
  bool validateHistory() const;
  HistoricalReview *historyItem(const EntityId &, const EntityId &, Tick,
                                StopPatternReview *&);
  std::vector<std::size_t> pendingAudits_;
  bool cameraNeeded(const Officer &) const;
  void ensureCamera(Officer &, Tick);
  void releaseCamera(Officer &, Tick);
  void sampleRecording(const RecordingInterval &);
  void assignAudits(Tick);
  bool validateAudits();
  bool validateStopReview(const TrafficStop &) const;
  bool validStopReferral(const ConductReferral &) const;
  bool reviewingStop(const TrafficStop &, const EntityId &, Tick) const;
  bool releaseAllowed(const TrafficStop &, Tick) const;
  const TrafficStop *stopForReview(const EntityId &) const;
  struct Playback {
    BodyCameraClip *clip{};
    Tick *updated{};
    CameraAudit *audit{};
    const EntityId *sourceKey{};
  };
  Playback playbackFor(const EntityId &,const EntityId &,const EntityId &,Tick);
  void completeAudit(CameraAudit &, Misconduct, Tick);
  bool validateMedia() const;
  ConductReferral *reviewFor(const EntityId &, const EntityId &, Tick);
  bool queueComplaint(ConductReferral);
  bool validateReviews();
  bool validateDiscipline() const;
  bool eligibleForWarrant(const Incident &, const EntityId &) const;
  bool canStandDown(const Officer &, Tick) const;
  void standDown(Officer &, Tick);
  static void restoreDuty(Officer &);
  void advanceReviews(Tick);
  bool captureBribe(const Officer &, const EntityId &, Tick,
                    const std::vector<BribeObservation> &);
  std::vector<EventSink> sinks_;
  RouteCost routeCost_;
  void emit(SimulationEvent);
  bool loadSnapshot(const SimulationSnapshot &);
  bool validatePanicState() const;
  bool canDivert(const TrafficStop &, const Officer &, Tick) const;
  void finishStop(TrafficStop &, Tick, const EntityId &);
  void clearSignal(Incident &, Tick);
  void advanceStatusChecks(Tick);
  bool confirmStatus(const EntityId &, const EntityId &, const EntityId &, Tick);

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
  bool addCivilianVehicle(EntityId vehicleId, EntityId actorId);
  std::optional<ComplianceDecision> attemptImpersonation(
      EntityId actor, EntityId vehicle, EntityId civilian, AuthorityContext perception,
      EntityId reportId, Position location, Tick now);
  std::optional<RecognitionResult> observeOfficerClaim(const VehicleClaimObservation &);
  bool idleOfficer(std::string_view officerId, Tick now, Tick duration);
  std::optional<bool> offerBribe(std::string_view civilianId, Tick now);
  std::optional<bool> offerBribe(std::string_view civilianId, Tick now,
                                 const std::vector<BribeObservation> &observations);
  bool startBodyCamera(const EntityId &officerId, EntityId recordingId, Tick now);
  const auto &cameraAudits() const { return audits_; }
  bool stopBodyCamera(const EntityId &officerId, Tick now);
  bool stopBodyCamera(const EntityId &, Tick, bool authorized);
  bool fileComplaint(const EntityId &civilian, const EntityId &subject, Misconduct,
                     std::string statement, Tick eventAt, Tick filedAt);
  bool neglectCall(const EntityId &officer, Tick now);
  bool reportExcessiveForce(const EntityId &encounter, const EntityId &witness,
                            std::string statement, Tick now);
  bool submitArrivalReport(const EntityId &officer, bool claimedArrival, Tick now);
  bool attachFootage(const EntityId &caseId, VideoSource, EntityId recording,
                     EntityId owner, std::size_t frames, Tick now);
  void setFrameReader(FrameReader reader) { frameReader_ = std::move(reader); }
  bool openFootage(const EntityId &caseId, const EntityId &investigator,
                   const EntityId &recording, Tick now);
  std::optional<VideoFrame> readFootageFrame(const EntityId &caseId,
      const EntityId &investigator, const EntityId &recording, Tick now);
  bool confirmFramePresented(const EntityId &caseId, const EntityId &investigator,
      const EntityId &recording, std::size_t frameIndex, Tick now);
  bool recordVideoFinding(const EntityId &caseId, const EntityId &investigator,
      const EntityId &recording, VideoFinding, std::string notes, Tick now,
      Misconduct suspected = Misconduct::SupervisorObservation);
  bool finishInquiry(const EntityId &caseId, const EntityId &investigator,
                     bool corroborated, std::string notes, Tick now);
  bool fileAppeal(const EntityId &subject, const EntityId &caseId, std::string grounds, Tick now);
  bool resolveAppeal(const EntityId &subject, const EntityId &caseId, const EntityId &reviewer,
                     AppealStatus result, std::string ruling, Tick now);
  void setFootageReviewer(FootageReviewer review) { footageReviewer_ = std::move(review); }
  const auto &referrals() const { return referrals_; }
  bool layOffOfficer(const EntityId &officer, const EntityId &commander, LayoffReason, Tick);
  bool recallOfficer(const EntityId &officer, const EntityId &commander, Tick);
  std::optional<DisciplineAction> decideDiscipline(const EntityId &caseId,
      const EntityId &commanderId, bool sustain, Tick now);
  // The authoritative host verifies the warrant and physical contact.
  bool arrestOfficer(const EntityId &caseId, const EntityId &warrantId,
                     const EntityId &arrestingId, const EntityId &incidentId, Tick now);
  bool addVehicle(EmergencyVehicle);
  bool setEmergencyLights(std::string_view, std::string_view, bool, Tick);
  bool setSiren(std::string_view, std::string_view, SirenMode, Tick);
  bool beginVehicleGrappler(VehicleGrapplerSession);
  std::optional<VehicleGrapplerDecision>
      updateVehicleGrappler(std::string_view, VehicleGrapplerSignal, Tick);
  RecognitionResult recognize(const Officer &, const IdentityProfile &,
                              double) const;
  ComplianceDecision evaluateCompliance(AuthorityContext) const;
  bool reportIncident(Incident);
  bool addBusiness(Business);
  const auto &businesses() const { return businesses_; }
  bool pressBusinessPanic(EntityId callId, EntityId businessId, Tick now);
  bool pressOfficerPanic(EntityId callId, EntityId officerId, Position location, Tick now);
  // Trusted dispatch input after independent verification.
  bool confirmFalseAlarm(std::string_view callId, Tick now);
  bool openInvestigation(Investigation);
  bool recordWitness(EntityId, WitnessStatement);
  bool scheduleWitnessVisit(const EntityId &id, const EntityId &investigation,
                            const EntityId &witness, VisitPlace, Position, Tick due);
  std::optional<VisitOutcome> interviewWitness(const EntityId &visit, const EntityId &officer,
                                                const WitnessContact &, Tick now);
  bool cancelWitnessVisit(const EntityId &visit, Tick now);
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
  bool endApprehension(const EntityId &encounter, Tick now);
  std::optional<ResponseDecision>
  updateApprehension(std::string_view, ComplianceSignal, bool, Tick);
  std::optional<ResponseDecision> updateApprehension(std::string_view,
                                                     ComplianceSignal,
                                                     EncounterThreat, Tick);
  PursuitDecision planPursuit(const PursuitContext &) const;
  std::optional<PursuitDecision> beginPursuit(const PursuitContext &, Tick now);
  bool endPursuit(const EntityId &officer, Tick now);
  const auto &apprehensions() const { return h_; }
  const std::vector<DecisionTrace> &decisionTrace() const { return trace_; }
  std::optional<Incident> reportTrafficObservation(EntityId, Position,
                                                   TrafficViolation,
                                                   Tick) const;
  std::vector<DispatchAssignment> dispatch(Tick);
  void setRouteCost(RouteCost query) { routeCost_ = std::move(query); }
  // nullopt rejects a stale/invalid update. An empty vector means accepted
  // with no new assignments. Call dispatch again when resources change.
  std::optional<std::vector<DispatchAssignment>> updateTravel(const TravelUpdate &);
  bool resolveIncident(std::string_view incidentId, Tick now);
  std::optional<Disposition> reviewConduct(std::string_view incidentId,
                                           const ConductReport &report);
  // Use the same observation tick. Starts at Contact, preserving surrender
  // and release paths. The lower-level beginCustody remains host-authoritative.
  bool beginReviewedCustody(std::string_view incidentId, const ConductReport &report);
  bool requestCover(std::string_view incidentId, std::string_view officerId, Tick now);
  bool verifyPartner(std::string_view incidentId, std::string_view observerId,
                     std::string_view officerId, Tick now);
  bool returnToService(std::string_view officerId, Position position, Tick now);
  const auto &incidents() const { return i_; }
  const auto &officers() const { return o_; }
  const auto &agencies() const { return a_; }
  ResponsePlan planResponse(const Incident &, const Officer &) const;
  DetectionResult assessDetection(const Officer &,
                                  const DetectionObservation &) const;
  PlateCheckResult checkPlate(const VehicleObservation &) const;
  bool addCamera(CameraSite);
  bool watchPlate(PlateWatch);
  bool clearPlateWatch(const EntityId &investigation, const EntityId &plate, Tick);
  std::vector<RadioTransmission> stolenAlertsFor(const EntityId &officer, Tick) const;
  // The dispatch incident uses the alert ID. Call requestCover on that incident.
  bool beginStolenVehicleFollow(const EntityId &alert, const EntityId &officer,
                                const VehicleObservation &, const EntityId &plate,
                                const VehicleDescription &, Tick);
  bool trackVehicle(const EntityId &alert, Position officer, const VehicleObservation &, Tick);
  bool signalHighRiskStop(const EntityId &alert, StopRisk, bool safeLocation, Tick);
  bool orderVehicleExits(const EntityId &alert, const VehicleObservation &stopped,
                         std::vector<EntityId> driverFirst, Tick);
  bool reportOccupantExited(const EntityId &alert, const EntityId &occupant, Tick);
  bool confirmOccupantSecured(const EntityId &alert, const EntityId &occupant, Tick);
  bool cancelVehicleFollow(const EntityId &alert, Tick);
  bool reportOccupantFlight(const EntityId &alert, const EntityId &person,
                            Position lastSeen, Tick);
  // Supply a fresh sighting. Returns the selected officer, leaving two at the stop.
  std::optional<EntityId> beginFootPursuit(const EntityId &alert, const EntityId &person,
                                           Position sighting, bool safeToPursue, Tick);
  bool updateFootPursuit(const EntityId &alert, const EntityId &officer,
                         Position officerPosition, Position sighting, Tick);
  bool finishFootPursuit(const EntityId &alert, const EntityId &person,
                         FlightState outcome, Tick);
  bool startStolenVehicleStop(const EntityId &alertId, const EntityId &officer,
                              const VehicleObservation &, const EntityId &observedPlate,
                              const VehicleDescription &observedDescription, Tick);
  bool captureVehicle(const EntityId &site, EntityId clip, const VehicleObservation &,
                      EntityId observedPlate, double confidence, Tick);
  bool verifyPlate(const EntityId &site, const EntityId &clip, const EntityId &officer,
                   const EntityId &visualPlate, Tick);
  std::optional<CameraPuzzle> beginCameraPuzzle(const EntityId &site, const EntityId &actor, Tick);
  bool solveCameraPuzzle(const EntityId &site, const EntityId &actor,
                         const std::vector<unsigned> &symbols, Tick);
  bool interruptCamera(const EntityId &site, const EntityId &actor, Tick);
  std::optional<std::vector<CameraSighting>> cameraFeed(
      const EntityId &site, const EntityId &actor, Tick) const;
  TrafficEnforcementDecision
  assessTrafficViolation(const Officer &, const VehicleObservation &) const;
  bool startTrafficStop(TrafficStop);
  bool startTrafficStop(TrafficStop, bool deferDocuments);
  bool requestStopDocuments(const EntityId& driver,const EntityId& lead,Tick);
  bool setStopSafeToRelease(std::string_view civilianId, bool safe, Tick now);
  bool endTrafficStop(std::string_view civilianId, Tick now);
  bool submitDocuments(std::string_view, DocumentStatus, Tick);
  std::optional<EntityId> requestSupervisor(std::string_view, Tick);
  bool arriveTrafficSupervisor(const EntityId &driver, const EntityId &unit, Tick);
  bool hearStopAccount(const EntityId &driver, const EntityId &supervisor,
                       const EntityId &speaker, StopGrounds, std::string, Tick);
  bool noteMissingStopFootage(const EntityId &driver, const EntityId &supervisor,
                              std::string reason, Tick);
  std::optional<StopDecision> assessStop(const EntityId &driver,
                                         const EntityId &supervisor, Tick) const;
  bool decideStop(const EntityId &driver, const EntityId &supervisor,
                  StopDecision, std::string reason, Tick);
  std::optional<EntityId> releaseAndReferFalseStop(
      const EntityId &driver, const EntityId &supervisor,
      std::string releaseReason, std::string basisForIntent, Tick now);
  bool beginCustody(CustodyRecord);
  const auto &stopHistory() const { return history_; }
  const auto &trafficCases() const { return trafficCases_; }
  bool recordTrafficAction(const EntityId &caseId, const EntityId &driver,
                           const EntityId &officer, TrafficAction, std::string grounds, Tick,
                           Credits fine = 0);
  bool openFineAccount(const EntityId &driver, Credits openingBalance);
  std::optional<Credits> fineBalance(const EntityId &driver) const;
  bool payFine(const EntityId &driver, const EntityId &caseId, EntityId receipt,
               Credits amount, Tick);
  std::vector<EntityId> trafficRecord(const EntityId &driver) const;
  std::vector<DismissalNotice> dismissalNotices(const EntityId &driver) const;
  bool acknowledgeDismissal(const EntityId &driver, const EntityId &caseId);
  bool suspendForPattern(const EntityId &patternId, const EntityId &iaCommander,
                         std::string reason, Tick);
  bool reopenTrafficCase(const EntityId &patternId, const EntityId &investigator,
                         const EntityId &caseId, std::string reason, Tick);
  bool resolveTrafficCase(const EntityId &caseId, const EntityId &reviewer,
                          TrafficCaseState decision, std::string ruling, Tick);
  const auto &patternReviews() const { return patterns_; }
  bool beginPatternReview(const EntityId &caseId, const EntityId &investigator, Tick);
  bool noteMissingHistory(const EntityId &item, const EntityId &investigator,
                          std::string reason, Tick);
  bool finishPatternReview(const EntityId &caseId, const EntityId &investigator,
                           std::string notes, Tick);
  bool transitionCustody(std::string_view, CustodyState, Tick);
  void tick(Tick);
  const auto &investigations() const { return v_; }
  const auto &custodyRecords() const { return c_; }
  const auto &trafficStops() const { return t_; }
  const auto &vehicles() const { return vehicle_; }
  const auto &grapplerSessions() const { return grappler_; }
};
} // namespace civic_sentinel
