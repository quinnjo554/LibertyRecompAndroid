# Test and fix bugs on the Retroid Pocket 5

Use this handoff for RP5 crashes, launch failures, rendering regressions, and frame pacing bugs. Run commands from the repository root.

## Identify the device and build

1. Start from `rp5-stability`. Record `git rev-parse HEAD` and `git status --short`.
2. Run `adb devices -l`. Confirm the RP5 is listed as `device`. Accept the USB debugging prompt on the RP5 if it shows as `unauthorized`. Set `SERIAL` to the RP5 serial when multiple devices are attached. Commands using raw `adb` need `adb -s "$SERIAL"` in that case.
3. Record the installed app version, Android version, active Vulkan driver, save or mission, display settings, and any `args.txt` or live cvar overrides. The launch report records the build and driver. Record the RP5 performance and fan modes for performance tests. [Launch reports and crash logs](INSTALL.md#collecting-information-without-a-pc)
4. For a candidate build, follow the [APK build steps](BUILDING.md#steps). Run `python tools/setup_repo.py` for pinned dependencies and patches on a fresh checkout. Keep the unstripped libraries from the exact build you install. The branch has Linux native-build changes, but the documented Windows Git Bash sequence is the reference for the full APK workflow. If an update fails with a signing mismatch, preserve the installed game and saves and use the upgrade instructions. [Upgrading](INSTALL.md#upgrading-to-a-newer-version)

If the RP5 or ADB is unavailable, run applicable host checks and report device verification as blocked.

## Reproduce and collect evidence

1. Reproduce on the current build before changing code. Write down the shortest route, expected behavior, actual behavior, and frequency. Use the same save, route, driver, and settings for the baseline and candidate.
2. Capture logs before restarting or running a measurement script. `install.sh` clears logcat when it launches the game. Use `--no-launch` if you need to install first and control launch separately.

   ```bash
   bash os/android/scripts/logs.sh --pull
   adb logcat -b crash -d -v threadtime
   bash os/android/scripts/symbolize.sh
   ```

   Use `symbolize.sh` for a native crash with matching unstripped libraries. Save the signal, fault address, build ID, and first relevant frames. Without ADB, use **Play (Debug Log)**, then collect the launch report and the launcher crash report. [Device-only log capture](INSTALL.md#collecting-information-without-a-pc)

3. Choose a run that exercises the symptom. Use a distinct label for each run and inspect `summary.txt` in the output directory.

   | Symptom | Run | Evidence |
   | --- | --- | --- |
   | Launch, black frame, rendering regression | `bash os/android/scripts/regress.sh rp5-before`, then `bash os/android/scripts/regress.sh rp5-after --ref rp5-before` | Save-point screenshot, frame timing, and error scan. Add manual steps for bugs that require input. |
   | Intermittent exit | `bash os/android/scripts/soak.sh rp5-soak --minutes 10` | Process survival, exit info, and crash log. Drive the same route on both builds if the bug needs gameplay. |
   | Stutter or FPS drop | `bash os/android/scripts/fps.sh 10` during gameplay | Presented FPS over the same route and sampling window. Use repeated samples with comparable device temperature. |

   To isolate settings, repeat the same reproduction with `regress.sh <label> --safe`. Keep the normal-mode result. For frame pacing diagnosis, use `frame_timeline.sh` after saving existing logs and `live_cvars.txt`. The script clears logcat and replaces and removes the live cvar file. [Settings and profiling](ADVANCED.md)

## Fix and verify

1. Trace the first relevant failure to its owner. Start with the files below, then follow the failing call path.

   | Evidence | Start here |
   | --- | --- |
   | Launcher, install, or Java crash | [Android app sources](../../os/android/app/src/main/java/com/libertyrecomp) |
   | Guest crash near `sub_8297CE78` | [Android stale-object guard](../../glue/rexglue-sdk-main/gta4-recomp/src/android/android_stale_object_guard.cpp), [generated patch tool](../../glue/rexglue-sdk-main/gta4-recomp/tools/apply_generated_patches.py), and [guard test](../../glue/rexglue-sdk-main/tests/unit/system/gta4_stale_child_guard_test.cpp) |
   | Vulkan, rendering, or presented frames | [Native renderer](../../glue/rexglue-sdk-main/src/graphics/gta4_native/graphics_system.cpp) and [FPS overlay](../../glue/rexglue-sdk-main/gta4-recomp/src/gta4_fps_overlay.cpp) |

2. For generated guest code fixes, update the patch tool and checked-in generated output together. The `sub_8297CE78` regression checks both child-table loads. For settings bugs, check which value wins among packaged defaults, saved Display settings, `args.txt`, and live overrides. [Packaged defaults](../../os/android/app/src/main/assets/default_args.txt)
3. Run the relevant host tests. Enable `REXGLUE_BUILD_TESTS=ON` when configuring the SDK and build the `unit_tests` target. Use the [unit test registration](../../glue/rexglue-sdk-main/tests/unit/CMakeLists.txt) to find coverage for the changed code. Run `git diff --check` before committing.
4. Install the candidate and confirm the app version. Repeat the original reproduction and one save-point smoke run. For intermittent bugs, repeat the same route and record attempts, failures, and run duration for each build.
5. Hand back the baseline and candidate SHAs, device and driver, exact reproduction, before and after results, host test results, and relevant artifact paths. Record any checks you could not run. Keep raw logs, APKs, saves, and device identifiers out of the commit.

Dependency patches are tracked under `cmake/dependency-patches/`. Setup can leave patched submodules marked dirty. Check the patch manifest and stage the files for the fix explicitly. [Dependency patch manifest](../../cmake/dependency-patches/manifest.json)
