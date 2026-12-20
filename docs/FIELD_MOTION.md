# Recorded field motion and Godot playback

[Pedestrian encounters](PEDESTRIAN_STOPS.md) supplies the state graph. The field capture example follows its voluntary branch, requests a bystander's account, listens and checks a detail. Godot renders these three recorded windows in parallel for comparison. The viewer is an offline replay without audio, live input or an engine plugin.

## Play or regenerate

The Windows SDK ships with a generated examples/field_view/field.bin. Import examples/field_view/project.godot into Godot 4.7 and run the scene. For source builds start from the repository root in an MSVC developer shell.

```sh
cmake -S . -B build/core -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build/core
cmake --install build/core --prefix build/sdk
cmake -S examples/dispatch_game -B build/view -G Ninja -DCMAKE_BUILD_TYPE=Release -DCivicSentinel_DIR=C:/project/build/sdk/lib/cmake/CivicSentinel
cmake --build build/view --target field_capture
build/view/field_capture.exe assets/field_motion examples/field_view/field.bin
godot --headless --path examples/field_view --import
godot --path examples/field_view -- --capture
```

Change C:/project to the absolute source directory. With the Windows SDK, use bin/field_capture.exe and share/alesf/field_motion. Omit the final `-- --capture` to animate continuously. Capture mode renders frame 78 to field-preview.png after validating all transforms. Append `--sequence` for 116 PNGs. Use a graphics-enabled Godot process for rendering. The source project requires the generated file before playback.

## Motion assets

Use the rig construction and three bindClip calls in [field_capture.cpp](../examples/dispatch_game/field_capture.cpp). These keys are local to the host's rig bindings. The CMake install includes the clips with ozz enabled. The sample uses a stationary lower body, 85% upper additive weight and a live face target for head aim.

| Behavior | Upper key | Motion source |
| --- | --- | --- |
| LE_PED_ACCOUNT | Add_OpenQuestion | respond.ozz, participant 19 |
| LE_PED_LISTEN | Add_ListenNod | listen.ozz, damped early motion from participant 19 |
| LE_PED_CHECKBACK | Add_Recall | explain.ozz, participant 18 |

Source material is [CMU conversation trial 18_09](https://mocap.cs.cmu.edu/search.php?subjectnumber=18&trinum=9) and its paired 19_09 performance. See the packaged NOTICE.md and MIT attribution. The source clips are conversation recordings. No dedicated police recording session occurred. Movement outside these three states still requires host clips. The listening layer is a subtle shift, not a captured nod. Hand twist and finger poses come from the rig. Feet remain planted. The data is unsuitable for reproducing original travel distances.

To rebuild with upstream ozz 0.16 source available locally, compile tools/field_motion/pack.cpp as C++20 alongside src/animation/offline/{raw_animation,raw_animation_utils,animation_builder}.cc from ozz. Include upstream include and src and link the ozz-enabled static SDK. Place 18_09.bvh and 19_09.bvh from the [BVH mirror](https://github.com/una-dinosauria/cmu-mocap/tree/master/data) in build. With NumPy and SciPy installed, run:

```sh
python tools/field_motion/retarget.py build/field_pack.exe assets/field_motion/pab_skeleton.ozz build assets/field_motion
```

The tool verifies source hashes, omits calibration, decimates from 120 Hz to 60 Hz, computes limb swing in torso space and eases quaternion deltas toward the neutral pose at each seam. Raw motion files are excluded.

## Verification

The trusted local capture format starts with ALESF1, the joint count and one name per line. Each state ID line is followed by 116 frames of little-endian column-major float32 model matrices in source joint order. Godot resolves names and computes local poses relative to each mesh parent. Capture checks reconstructed origins and basis vectors against SDK output with a 0.001 error limit. The supplied recording on Windows Godot 4.7.2 mapped all 54 mesh bones from 67 SDK joints. Maximum error across 348 poses was 0.00000436 or less. The rendered video repeats the 116-frame comparison three times. This verifies the sample rig only.

## Body-camera timing analysis

[NYC CCRB case 202300835, BR 16 account](https://www.nyc.gov/assets/ccrb/downloads/pdf/closing-reports/202300835_RedactedClosingReport.pdf) gives elapsed video timestamps. These are report annotations, not independent frame measurements. The interval at 00:30–00:42 is 12 seconds from first sighting to people turning. Eight more seconds pass until the officer is visible in front of them. At 00:53 another person appears filming. Audio starts at 01:00. No spoken cadence can be inferred for the first minute.

The report places departure at 03:50, an order to remain at 03:53 and explicit confirmation of detention at 04:09. The supervisor arrival at 13:20 precedes release at 16:28 by 188 seconds. The 3-second and 16-second intervals around departure describe a contested detention. The departureReplay test uses those timestamps as stimuli and intentionally diverges. With no independent grounds, the request for a supervisor cannot keep this encounter active. The test clock uses seconds, and intervening state assignments are synthetic.

For comparison, [Chicago COPA 2022-0001794, section V, attachments 4 and 12](https://www.chicagocopa.org/wp-content/uploads/2023/12/2022-0001794_FSR.pdf) describes two cameras at the same encounter with approximately seven and eight minutes of footage. One includes supervisor travel. Recording lengths are not interchangeable with detention or dialogue duration. Neither report supplies a representative command-pause distribution. The SDK's existing speech pauses remain authored.
