# Behavior authoring addendum

Append this block to the master behavior request for each batch. Preserve the existing 12-field catalog. These supplemental numbers map to Stack, Voice and Audio in catalog fields 7–9. Keep the transition, failsafe and source fields intact.

9. **Skeletal rig and IK targets.** Supply exact base and upper additive clip keys, dominant and support hand anchors, ordered gaze fallbacks and release conditions for every behavior. Specify which model-space target inputs are required, which hand wins an anchor conflict and what happens when tracking is lost. Identify the rig mapping and any required upper mask. Distinguish suggested animation cues from observed evidence.
10. **Dynamic voice line.** Provide the literal template, every named slot and its observed or received source, delivery enum, baseline rate, semitone offset and pause. Include a no-speech condition. Never inject facts unknown to the speaker. Test absent slots, stress endpoints and a late worker result.
11. **Audio DSP and routing.** Specify local3D, radio, bandpass, squelch and openMic explicitly. For radio with simultaneous local speech, request openMic on speak and send the dry buffer to the spatial emitter. Include mic key timing and who can hear each bus.

Use [the catalog](HIGH_RISK_CATALOG.md) and [runtime contracts](MOTION_VOICE.md) together. A clip key is not evidence that an asset is available. Verify clip binding and target transforms with each shipping rig.
