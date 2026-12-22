/*
 @licstart  The following is the entire license notice for the JavaScript code in this file.

 The MIT License (MIT)

 Copyright (C) 1997-2020 by Dimitri van Heesch

 Permission is hereby granted, free of charge, to any person obtaining a copy of this software
 and associated documentation files (the "Software"), to deal in the Software without restriction,
 including without limitation the rights to use, copy, modify, merge, publish, distribute,
 sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is
 furnished to do so, subject to the following conditions:

 The above copyright notice and this permission notice shall be included in all copies or
 substantial portions of the Software.

 THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING
 BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND
 NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM,
 DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.

 @licend  The above is the entire license notice for the JavaScript code in this file
*/
var NAVTREE =
[
  [ "AmurCore", "index.html", [
    [ "AI contributor instructions — RC API v2", "md_AGENTS.html", [
      [ "Owner override (2026-11-13): v2 only", "md_AGENTS.html#autotoc_md1", null ],
      [ "Mission", "md_AGENTS.html#autotoc_md2", null ],
      [ "Safe working protocol", "md_AGENTS.html#autotoc_md3", null ],
      [ "Coordinated repos", "md_AGENTS.html#autotoc_md4", null ],
      [ "AmurCore details", "md_AGENTS.html#autotoc_md5", null ],
      [ "Original repository guidelines (preserved)", "md_AGENTS.html#autotoc_md7", null ],
      [ "Repository Guidelines", "md_AGENTS.html#autotoc_md8", [
        [ "Project Structure & Modules", "md_AGENTS.html#autotoc_md9", null ],
        [ "Build, Test, Run", "md_AGENTS.html#autotoc_md10", null ],
        [ "Coding Style & Naming", "md_AGENTS.html#autotoc_md11", null ],
        [ "Testing Guidelines", "md_AGENTS.html#autotoc_md12", null ],
        [ "Commit & PR Guidelines", "md_AGENTS.html#autotoc_md13", null ],
        [ "Configuration & Security Tips", "md_AGENTS.html#autotoc_md14", null ],
        [ "Mandatory CI before handoff or phase advancement", "md_AGENTS.html#autotoc_md15", null ],
        [ "P1 manual gates and CI continuation", "md_AGENTS.html#autotoc_md16", null ]
      ] ]
    ] ],
    [ "2.0.2 (2026-12-15)", "md_CHANGELOG.html", [
      [ "2.0.1 (2026-12-14)", "md_CHANGELOG.html#autotoc_md19", [
        [ "Fix", "md_CHANGELOG.html#autotoc_md18", null ],
        [ "Fix", "md_CHANGELOG.html#autotoc_md20", null ]
      ] ],
      [ "2.0.0 (2026-12-14)", "md_CHANGELOG.html#autotoc_md21", [
        [ "Feat", "md_CHANGELOG.html#autotoc_md22", null ],
        [ "Fix", "md_CHANGELOG.html#autotoc_md23", null ],
        [ "Refactor", "md_CHANGELOG.html#autotoc_md24", null ]
      ] ],
      [ "1.0.0 (2025-02-28)", "md_CHANGELOG.html#autotoc_md25", [
        [ "BREAKING CHANGE", "md_CHANGELOG.html#autotoc_md26", null ],
        [ "Feat", "md_CHANGELOG.html#autotoc_md27", null ],
        [ "Fix", "md_CHANGELOG.html#autotoc_md28", null ]
      ] ],
      [ "0.2.0 (2023-04-30)", "md_CHANGELOG.html#autotoc_md29", [
        [ "Feat", "md_CHANGELOG.html#autotoc_md30", null ],
        [ "Fix", "md_CHANGELOG.html#autotoc_md31", null ]
      ] ]
    ] ],
    [ "OOP Patterns Suggestions", "md_patterns.html", [
      [ "Strategy — управление **(реализовано частично)**", "md_patterns.html#autotoc_md33", null ],
      [ "Command — навигация **(не реализовано)**", "md_patterns.html#autotoc_md34", null ],
      [ "Observer / Pub-Sub — обновления данных **(реализовано частично)**", "md_patterns.html#autotoc_md35", null ],
      [ "Builder — сборка proto **(реализовано частично)**", "md_patterns.html#autotoc_md36", null ],
      [ "State — соединение и UI **(реализовано частично)**", "md_patterns.html#autotoc_md37", null ],
      [ "Factory Method / Abstract Factory — инициализация сервисов **(реализовано частично)**", "md_patterns.html#autotoc_md38", null ],
      [ "Adapter — границы с proto **(реализовано частично)**", "md_patterns.html#autotoc_md39", null ],
      [ "Template Method — потоки/воркеры **(реализовано частично)**", "md_patterns.html#autotoc_md40", null ],
      [ "Decorator / Composite — оверлеи карты **(реализовано частично)**", "md_patterns.html#autotoc_md41", null ],
      [ "Dependency Injection — тестируемость **(не реализовано)**", "md_patterns.html#autotoc_md42", null ],
      [ "Memento — история целей **(реализовано)**", "md_patterns.html#autotoc_md43", null ],
      [ "Guarded Suspension / Monitor Object — синхронизация **(реализовано частично)**", "md_patterns.html#autotoc_md44", null ]
    ] ],
    [ "RC API v2 — cross-repository implementation plan", "md_PLAN.html", [
      [ "Active owner-approved base prototype — 2026-11-27", "md_PLAN.html#autotoc_md46", null ],
      [ "Product contract (approved requirements)", "md_PLAN.html#autotoc_md47", null ],
      [ "Ground-truth code pointers", "md_PLAN.html#autotoc_md48", null ],
      [ "Work phases and gates (do not skip)", "md_PLAN.html#autotoc_md49", null ],
      [ "Required contract details before wiring P1/P2", "md_PLAN.html#autotoc_md50", null ],
      [ "Implementation rules for every contributor", "md_PLAN.html#autotoc_md51", null ],
      [ "Owner-approved phase overlap — 2026-11-10", "md_PLAN.html#autotoc_md52", null ],
      [ "Open decisions and constraints", "md_PLAN.html#autotoc_md53", null ],
      [ "Handoff (append on each change)", "md_PLAN.html#autotoc_md54", [
        [ "AmurCore current lane", "md_PLAN.html#autotoc_md55", null ]
      ] ],
      [ "P1 progress checkpoint — 2026-11-01", "md_PLAN.html#autotoc_md56", null ],
      [ "P1 CI and regression checkpoint — 2026-11-01", "md_PLAN.html#autotoc_md57", null ],
      [ "Verified P1 automated CI checkpoint — 2026-11-01 (after actual Actions execution)", "md_PLAN.html#autotoc_md58", null ],
      [ "P1 loopback / compatibility expansion — 2026-11-01", "md_PLAN.html#autotoc_md59", null ],
      [ "P1 current automated acceptance — verified on GitHub Actions, 2026-11-01", "md_PLAN.html#autotoc_md60", null ],
      [ "P1 regression hardening — 2026-11-08", "md_PLAN.html#autotoc_md61", null ],
      [ "P1 gRPC legacy-after-v2 regression — 2026-11-08", "md_PLAN.html#autotoc_md62", null ],
      [ "P1 CI verified after descriptor regression — 2026-11-08", "md_PLAN.html#autotoc_md63", null ],
      [ "P1 cross-repo real gRPC peer test (2026-11-08)", "md_PLAN.html#autotoc_md64", null ],
      [ "P1 real-peer CI gate (2026-11-08)", "md_PLAN.html#autotoc_md65", null ],
      [ "Verified P1 cross-repository real-peer CI — 2026-11-08", "md_PLAN.html#autotoc_md66", null ],
      [ "P1 real-peer disconnect contract — 2026-11-08", "md_PLAN.html#autotoc_md67", null ],
      [ "Verified P1 transport disconnect and retry regression — 2026-11-08", "md_PLAN.html#autotoc_md68", [
        [ "Verified docs and code CI handoff — 2026-11-08", "md_PLAN.html#autotoc_md69", null ],
        [ "P1 paired rc_agent failed-stream regression — 2026-11-08", "md_PLAN.html#autotoc_md70", null ]
      ] ],
      [ "P1 paired real-peer stream shutdown — 2026-11-08", "md_PLAN.html#autotoc_md71", [
        [ "Verified P1 active-stream cancellation on current code — 2026-11-08", "md_PLAN.html#autotoc_md72", null ],
        [ "P1 concurrent streaming cancellation regression — 2026-11-08", "md_PLAN.html#autotoc_md73", null ]
      ] ],
      [ "P1 real map gRPC transport acceptance (CI) — 2026-11-08", "md_PLAN.html#autotoc_md74", null ],
      [ "P1 verified coherent map transport integration — 2026-11-08", "md_PLAN.html#autotoc_md75", [
        [ "Completed documentation deployment for coherent map CI — 2026-11-08", "md_PLAN.html#autotoc_md76", null ]
      ] ],
      [ "P1 real-peer legacy pose/zone stream isolation — 2026-11-08", "md_PLAN.html#autotoc_md77", null ],
      [ "P1 verified separate PoseStream and ZoneStream loopback — 2026-11-08", "md_PLAN.html#autotoc_md78", null ],
      [ "P1 stopped unary real-peer regression — 2026-11-08", "md_PLAN.html#autotoc_md79", [
        [ "P1 unary cancellation CI verified — 2026-11-08", "md_PLAN.html#autotoc_md80", null ],
        [ "P1 coordinated mixed unary/stream shutdown handoff — 2026-11-08", "md_PLAN.html#autotoc_md81", null ],
        [ "P1 rc_agent stream retry shutdown coordination — 2026-11-08", "md_PLAN.html#autotoc_md82", null ],
        [ "P1 optional battery peer handoff (2026-11-08)", "md_PLAN.html#autotoc_md83", null ],
        [ "P1 optional battery display (2026-11-08)", "md_PLAN.html#autotoc_md84", null ],
        [ "P1 BatteryState freshness (2026-11-08)", "md_PLAN.html#autotoc_md85", null ],
        [ "P1 disconnect battery guard (2026-11-08)", "md_PLAN.html#autotoc_md86", null ],
        [ "P1 ROS battery freshness regression (2026-11-08)", "md_PLAN.html#autotoc_md87", null ],
        [ "P1 battery presentation + freshness regression follow-up (2026-11-08)", "md_PLAN.html#autotoc_md88", null ],
        [ "P1 battery concurrency and reconnect regression — 2026-11-08", "md_PLAN.html#autotoc_md89", null ],
        [ "P1 battery regression extension — 2026-11-08", "md_PLAN.html#autotoc_md90", null ],
        [ "P1 battery refresh/status regression (2026-11-08)", "md_PLAN.html#autotoc_md91", null ],
        [ "P1 cross-transport battery snapshot isolation (2026-11-08)", "md_PLAN.html#autotoc_md92", null ],
        [ "P1 explicit absent battery handling (2026-11-08)", "md_PLAN.html#autotoc_md93", null ],
        [ "P1 battery test timing reliability (2026-11-08)", "md_PLAN.html#autotoc_md94", null ],
        [ "P1 CI trigger coverage correction — 2026-11-08", "md_PLAN.html#autotoc_md95", null ]
      ] ],
      [ "P1 ROS pipeline telemetry/gRPC snapshot race regression — 2026-11-08", "md_PLAN.html#autotoc_md96", null ],
      [ "P1 video pipeline snapshot mutex CI — VERIFIED 2026-11-08", "md_PLAN.html#autotoc_md97", [
        [ "P1 handoff — 2026-11-08 clean stream EOF regression", "md_PLAN.html#autotoc_md98", null ],
        [ "P1 idle MapStream cancellation regression — 2026-11-09", "md_PLAN.html#autotoc_md99", null ],
        [ "P1 map peer-EOF reconnect regression — 2026-11-09", "md_PLAN.html#autotoc_md100", null ],
        [ "P1 idle pose/zone stream cancellation regression — 2026-11-09", "md_PLAN.html#autotoc_md101", null ],
        [ "P1 PoseStream clean-EOF reconnect regression — 2026-11-09", "md_PLAN.html#autotoc_md102", null ],
        [ "P1 ZoneStream clean-EOF reconnect regression — 2026-11-09", "md_PLAN.html#autotoc_md103", null ],
        [ "P1 ZoneStream payload freshness and current-head CI — 2026-11-09", "md_PLAN.html#autotoc_md104", null ],
        [ "P1 real-peer callback mutex contention regression — 2026-11-09", "md_PLAN.html#autotoc_md105", null ],
        [ "P1 real-peer optional BatteryState snapshot regression — 2026-11-09", "md_PLAN.html#autotoc_md106", null ],
        [ "P1 optional BatteryState symmetry — 2026-11-09", "md_PLAN.html#autotoc_md107", null ],
        [ "P1 optional battery recovery regression — 2026-11-09", "md_PLAN.html#autotoc_md108", null ],
        [ "P1 zero-percent optional battery wire regression — 2026-11-09", "md_PLAN.html#autotoc_md109", null ],
        [ "P1 zero-percent battery real-peer symmetry — 2026-11-09", "md_PLAN.html#autotoc_md110", null ],
        [ "P1 real-peer empty ZoneMap replacement — 2026-11-09", "md_PLAN.html#autotoc_md111", null ],
        [ "P1 empty ZoneMap sender-side wire regression — 2026-11-09", "md_PLAN.html#autotoc_md112", null ],
        [ "P1 live ZoneStream populated-to-empty regression — 2026-11-09", "md_PLAN.html#autotoc_md113", null ],
        [ "P1 live ZoneStream empty-to-populated recovery — 2026-11-09", "md_PLAN.html#autotoc_md114", null ],
        [ "P1 live ZoneMap recovery real-peer symmetry — 2026-11-09", "md_PLAN.html#autotoc_md115", null ],
        [ "P1 gRPC stream acknowledgement and consecutive map snapshots — 2026-11-09", "md_PLAN.html#autotoc_md116", null ],
        [ "P1 TurtleBot3/Gazebo Sim acceptance preparation — 2026-11-09", "md_PLAN.html#autotoc_md117", null ]
      ] ],
      [ "P1 headless stream-regression checkpoint — 2026-11-09", "md_PLAN.html#autotoc_md118", [
        [ "P1 stream snapshot regression — 2026-11-09", "md_PLAN.html#autotoc_md119", null ],
        [ "P1 ZoneStream recovery on one RPC — 2026-11-10", "md_PLAN.html#autotoc_md120", null ],
        [ "P1 map-only stream snapshot isolation — 2026-11-10", "md_PLAN.html#autotoc_md121", null ],
        [ "P1 CI and occupancy payload handoff — 2026-11-10", "md_PLAN.html#autotoc_md122", null ],
        [ "P1 exact occupancy byte regression — 2026-11-10", "md_PLAN.html#autotoc_md123", null ],
        [ "P1 repeated binary OccupancyGrid stream regression — 2026-11-10", "md_PLAN.html#autotoc_md124", null ],
        [ "P1 combined legacy map regression — 2026-11-10", "md_PLAN.html#autotoc_md125", null ],
        [ "P1 map presence transition regression — 2026-11-10", "md_PLAN.html#autotoc_md126", null ],
        [ "P2 authorization handoff — 2026-11-10", "md_PLAN.html#autotoc_md127", null ],
        [ "P2 first implementation checkpoint — 2026-11-10", "md_PLAN.html#autotoc_md128", null ],
        [ "P2 robot-side libconfig endpoint binding — 2026-11-10", "md_PLAN.html#autotoc_md129", null ],
        [ "P2 map/TF2 frame bindings — 2026-11-10", "md_PLAN.html#autotoc_md130", null ],
        [ "P2 Nav2 endpoint bindings — 2026-11-10", "md_PLAN.html#autotoc_md131", null ],
        [ "P2 endpoint validation CI handoff — 2026-11-10 07:26 CET", "md_PLAN.html#autotoc_md132", null ],
        [ "P2 ROS2 Humble red CI remediation — 2026-11-10 08:27 CET", "md_PLAN.html#autotoc_md133", null ],
        [ "P2 BaseControl ROS2 compile gate — 2026-11-10 09:28 CET", "md_PLAN.html#autotoc_md134", null ],
        [ "P2 Nav2 cancellation correctness — 2026-11-10 10:28 CET", "md_PLAN.html#autotoc_md135", null ],
        [ "P2 rejected Nav2 goal regression — 2026-11-10 11:24 CET", "md_PLAN.html#autotoc_md136", null ],
        [ "P2 Nav2 stale-result lifecycle regression — 2026-11-10 12:20 CET", "md_PLAN.html#autotoc_md137", null ],
        [ "P2 Nav2 endpoint ROS2 regression — 2026-11-10 13:22 CET", "md_PLAN.html#autotoc_md138", null ],
        [ "P2 Nav2 offline startup and failure isolation — 2026-11-10 14:20 CET", "md_PLAN.html#autotoc_md139", null ],
        [ "P2 ROS2 Humble Nav2 GTest linker fix — 2026-11-10 15:27 CET", "md_PLAN.html#autotoc_md140", null ],
        [ "P2 Nav2 offline-action matrix — 2026-11-10 16:26 CET", "md_PLAN.html#autotoc_md141", null ],
        [ "2026-11-10 17:19 CET — ROS2 initialpose transport regression", "md_PLAN.html#autotoc_md142", null ],
        [ "2026-11-10 18:26 CET — mock Nav2 action transport regression", "md_PLAN.html#autotoc_md143", null ],
        [ "2026-11-10 19:22 CET — Nav2 cancellation acknowledgement runtime regression", "md_PLAN.html#autotoc_md144", null ],
        [ "2026-11-10 20:26 CET — Nav2 rejected-cancel outcome regression", "md_PLAN.html#autotoc_md145", null ],
        [ "2026-11-10 21:20 CET — Nav2 superseded-goal callback isolation", "md_PLAN.html#autotoc_md146", null ],
        [ "2026-11-10 22:26 CET — rejected replacement / late prior success regression", "md_PLAN.html#autotoc_md147", null ],
        [ "2026-11-10 23:27 CET — scoped Nav2 cancellation (P2)", "md_PLAN.html#autotoc_md148", null ]
      ] ],
      [ "P2 CI regression handoff — 2026-11-11", "md_PLAN.html#autotoc_md149", [
        [ "2026-11-11 01:24 CET — terminal Nav2 cancellation guard", "md_PLAN.html#autotoc_md150", null ],
        [ "2026-11-11 02:30 CET — pending cancel before Nav2 goal response", "md_PLAN.html#autotoc_md151", null ],
        [ "2026-11-11 03:28 CET — cancel/result terminal race regression", "md_PLAN.html#autotoc_md152", null ],
        [ "2026-11-11 04:27 CET — Nav2 test link regression", "md_PLAN.html#autotoc_md153", null ],
        [ "2026-11-11 05:28 CET — idempotent Nav2 cancel requests", "md_PLAN.html#autotoc_md154", null ],
        [ "2026-11-11 06:22 CET — pending cancel / replacement isolation", "md_PLAN.html#autotoc_md155", null ],
        [ "2026-11-11 07:30 CET — late Nav2 server recovery regression", "md_PLAN.html#autotoc_md156", null ],
        [ "2026-11-11 08:25 CET — stale canceled result after Nav2 goal replacement (P2)", "md_PLAN.html#autotoc_md157", null ],
        [ "2026-11-11 09:23 CET — deferred Nav2 cancellation dispatch generation fence", "md_PLAN.html#autotoc_md158", null ],
        [ "2026-11-11 11:21 CET — offline Nav2 cancel regression", "md_PLAN.html#autotoc_md159", null ],
        [ "2026-11-11 12:19 CET — offline cancel coverage across all Nav2 adapters", "md_PLAN.html#autotoc_md160", null ],
        [ "2026-11-11 13:20 CET — Nav2 rejected-goal recovery regression (P2)", "md_PLAN.html#autotoc_md161", null ],
        [ "2026-11-11 14:21 CET — stale Nav2 callback generation source regression", "md_PLAN.html#autotoc_md162", null ],
        [ "2026-11-11 15:24 CET — Nav2 stale feedback runtime regression", "md_PLAN.html#autotoc_md163", null ],
        [ "2026-11-11 18:25 CET — CI infrastructure resilience after repeated runner DNS failures", "md_PLAN.html#autotoc_md164", null ],
        [ "2026-11-11 20:20 CET — Nav2 cancellation target regression", "md_PLAN.html#autotoc_md165", null ],
        [ "2026-11-11 — ROS2 Humble Nav2 cancellation test linker repair", "md_PLAN.html#autotoc_md166", null ],
        [ "2026-11-12 01:25 CET — two-profile initial-pose ROS2 transport regression (P2)", "md_PLAN.html#autotoc_md167", null ],
        [ "2026-11-12 02:27 CET — P2 two-profile OccupancyGrid runtime regression", "md_PLAN.html#autotoc_md168", null ],
        [ "2026-11-12 03:20 CET — P2 two-profile odometry runtime isolation", "md_PLAN.html#autotoc_md169", null ],
        [ "2026-11-12 04:35 CET — P2 odometry test ROS2 Humble linker repair", "md_PLAN.html#autotoc_md170", null ],
        [ "2026-11-12 05:24 CET — P2 two-profile Nav2 action routing regression", "md_PLAN.html#autotoc_md171", null ],
        [ "2026-11-12 06:27 CET — concurrent two-profile Nav2 result isolation", "md_PLAN.html#autotoc_md172", null ],
        [ "2026-11-12 07:28 CET — P2 concurrent Nav2 failure isolation", "md_PLAN.html#autotoc_md173", null ],
        [ "2026-11-12 08:32 CET — P2 concurrent Nav2 cancellation isolation", "md_PLAN.html#autotoc_md174", null ],
        [ "2026-11-12 09:xx CET — P2 reverse-direction Nav2 cancellation regression", "md_PLAN.html#autotoc_md175", null ],
        [ "2026-11-12 11:xx CET — P2 Nav2 cancellation counter intermediate assertions", "md_PLAN.html#autotoc_md176", null ],
        [ "2026-11-12 13:xx CET — P2 libconfig endpoint profile regression", "md_PLAN.html#autotoc_md177", null ],
        [ "2026-11-12 14:xx CET — P2 two-profile velocity ROS2 topic routing", "md_PLAN.html#autotoc_md178", null ],
        [ "2026-11-12 15:xx CET — P2 mixed Twist/TwistStamped ROS2 endpoint regression", "md_PLAN.html#autotoc_md179", null ],
        [ "2026-11-12 16:xx CET — P2 velocity selector fail-closed regression", "md_PLAN.html#autotoc_md180", null ],
        [ "2026-11-12 17:xx CET — P2 auxiliary legacy velocity ROS endpoint binding", "md_PLAN.html#autotoc_md181", null ],
        [ "2026-11-12 18:xx CET — P2 velocity scaling config fail-closed", "md_PLAN.html#autotoc_md182", null ],
        [ "2026-11-12 19:xx CET — P2 auxiliary velocity ROS delivery regression", "md_PLAN.html#autotoc_md183", null ],
        [ "2026-11-12 20:xx CET — P2 nonfinite legacy velocity output guard", "md_PLAN.html#autotoc_md184", null ],
        [ "2026-11-12 21:xx CET — P2 full six-axis nonfinite legacy velocity regression", "md_PLAN.html#autotoc_md185", null ],
        [ "2026-11-12 22:xx CET — P2 malformed legacy protobuf velocity recovery", "md_PLAN.html#autotoc_md186", null ],
        [ "2026-11-12 23:xx CET — P2 angular nonfinite protobuf recovery regression", "md_PLAN.html#autotoc_md187", null ],
        [ "2026-11-13 00:xx CET — P2 Nav2 repeated cancellation regression and concurrent endpoint wiring", "md_PLAN.html#autotoc_md188", null ],
        [ "2026-11-13 — P2 auxiliary legacy velocity libconfig bindings (rc_agent peer)", "md_PLAN.html#autotoc_md189", null ],
        [ "2026-11-13 — P2 full Nav2 libconfig profile through production startup path", "md_PLAN.html#autotoc_md190", null ],
        [ "2026-11-13 — P2 trusted map/zones/TF2 libconfig profile + regression", "md_PLAN.html#autotoc_md191", null ],
        [ "2026-11-13 02:xx CET — P2 whitespace-only endpoint hardening", "md_PLAN.html#autotoc_md192", null ],
        [ "2026-11-13 — P2 reject embedded/padded whitespace in local endpoint names", "md_PLAN.html#autotoc_md193", null ],
        [ "2026-11-13 — P2 reject decoded control characters in trusted endpoint names", "md_PLAN.html#autotoc_md194", null ],
        [ "P2 odometry callback concurrency checkpoint — 2026-11-13", "md_PLAN.html#autotoc_md195", null ],
        [ "2026-11-13 — P2 legacy degenerate velocity-range regression", "md_PLAN.html#autotoc_md196", null ],
        [ "2026-11-13 — P2 degenerate-range reverse-direction DDS regression", "md_PLAN.html#autotoc_md197", null ],
        [ "2026-11-13 — OWNER CONTRACT OVERRIDE: RC API v2 ONLY (supersedes legacy compatibility)", "md_PLAN.html#autotoc_md198", null ],
        [ "2026-11-13 — v2-only cleanup checkpoint", "md_PLAN.html#autotoc_md199", null ],
        [ "2026-11-13 — v2-only motion safety: retire legacy polling and 255 scaling", "md_PLAN.html#autotoc_md200", null ],
        [ "2026-11-13 — v2 SI velocity six-axis ROS boundary regression", "md_PLAN.html#autotoc_md201", null ],
        [ "2026-11-13 — v2-only CI gate cleanup", "md_PLAN.html#autotoc_md202", null ],
        [ "2026-11-13 — synchronized six-axis v2 SI protobuf roundtrip", "md_PLAN.html#autotoc_md203", null ],
        [ "2026-11-13 — six-axis non-finite ROS velocity fail-closed regression", "md_PLAN.html#autotoc_md204", null ],
        [ "2026-11-13 — malformed odometry fail-closed at ROS state machine", "md_PLAN.html#autotoc_md205", null ],
        [ "2026-11-13 — ROS2 Humble CI linker regression repair", "md_PLAN.html#autotoc_md206", null ],
        [ "2026-11-13 — stamped ROS velocity fail-closed regression", "md_PLAN.html#autotoc_md207", null ],
        [ "2026-11-13 — complete six-axis odometry finiteness guard", "md_PLAN.html#autotoc_md208", null ],
        [ "2026-11-13 — isolated fail-closed velocity admission primitive (NOT wired to gRPC)", "md_PLAN.html#autotoc_md209", null ],
        [ "2026-11-13 — one-shot timeout signal for future ROS stop watchdog", "md_PLAN.html#autotoc_md210", null ],
        [ "2026-11-13 — fix failing v2 protobuf timeout smoke CI", "md_PLAN.html#autotoc_md211", null ],
        [ "2026-11-14 — P1 deterministic wire/safety regression checkpoint", "md_PLAN.html#autotoc_md212", null ],
        [ "2026-11-14 — P1 fail-safe stop latch on rejected motion", "md_PLAN.html#autotoc_md213", null ],
        [ "2026-11-14 — v2 watchdog stop-publication acknowledgement contract", "md_PLAN.html#autotoc_md214", null ],
        [ "2026-11-14 — remove unsafe one-shot stop-latch bypass (P1/P2 safety)", "md_PLAN.html#autotoc_md215", null ],
        [ "2026-11-14 — monotonic velocity admission rollback guard", "md_PLAN.html#autotoc_md216", null ],
        [ "2026-11-14 — cross-repo P2 watchdog handoff", "md_PLAN.html#autotoc_md217", null ],
        [ "2026-11-14 — cross-repository handoff: rc_agent ROS2 header repair", "md_PLAN.html#autotoc_md218", null ],
        [ "2026-11-14 — P2 ROS2 watchdog DDS integration regression", "md_PLAN.html#autotoc_md219", null ],
        [ "2026-11-14 — DDS deadman-release stop regression (handoff)", "md_PLAN.html#autotoc_md220", null ],
        [ "2026-11-14 — P2 DDS watchdog nonzero/disconnect regression", "md_PLAN.html#autotoc_md221", null ],
        [ "2026-11-14 — watchdog one-shot DDS regression (P2 handoff)", "md_PLAN.html#autotoc_md222", null ],
        [ "2026-11-14 — stamped TTL DDS watchdog regression", "md_PLAN.html#autotoc_md223", null ],
        [ "2026-11-14 — deterministic VelocityGate admission regressions", "md_PLAN.html#autotoc_md224", null ],
        [ "2026-11-14 — velocity session/lease/TTL fail-closed regressions", "md_PLAN.html#autotoc_md225", null ],
        [ "2026-11-14 — v2-only P1 acceptance gate correction", "md_PLAN.html#autotoc_md226", null ],
        [ "2026-11-14 — P1 v2-only automated acceptance wording", "md_PLAN.html#autotoc_md227", null ],
        [ "2026-11-15 — P2 Nav2 feedback callback synchronization", "md_PLAN.html#autotoc_md228", null ],
        [ "2026-11-15 — RobotInfo descriptor-switch stale-axis regression", "md_PLAN.html#autotoc_md229", null ],
        [ "2026-11-15 — P1 RobotInfo unsupported-major fail-closed UI regression", "md_PLAN.html#autotoc_md230", null ],
        [ "2026-11-15 — P1 RobotInfo whitespace identity fail-closed regression", "md_PLAN.html#autotoc_md231", null ]
      ] ],
      [ "Handoff — 2026-11-15, RobotInfo recovery regression", "md_PLAN.html#autotoc_md232", null ],
      [ "Handoff — 2026-11-15, non-finite DDS output regression", "md_PLAN.html#autotoc_md233", null ],
      [ "Handoff — 2026-11-15, non-finite DDS matrix expansion", "md_PLAN.html#autotoc_md234", null ],
      [ "Handoff — 2026-11-15, stamped DDS non-finite rejection", "md_PLAN.html#autotoc_md235", null ],
      [ "Handoff — 2026-11-15, late-command TTL safety regression", "md_PLAN.html#autotoc_md236", null ],
      [ "Handoff — 2026-11-15, SI velocity DDS passthrough", "md_PLAN.html#autotoc_md237", null ],
      [ "Handoff — 2026-11-15, ROS velocity topic alias fail-closed", "md_PLAN.html#autotoc_md238", null ],
      [ "Handoff — 2026-11-15, rc_agent gRPC stream mutex isolation", "md_PLAN.html#autotoc_md239", null ],
      [ "Handoff — 2026-11-15, live robot-side gRPC mutex regression", "md_PLAN.html#autotoc_md240", null ],
      [ "Handoff — 2026-11-15, robot-side gRPC live state-transition regression", "md_PLAN.html#autotoc_md241", null ],
      [ "Handoff — 2026-11-15, detached control-state gRPC regression", "md_PLAN.html#autotoc_md242", null ],
      [ "Handoff — 2026-11-15, fail-fast uninitialized streaming transport", "md_PLAN.html#autotoc_md243", null ],
      [ "Handoff — 2026-11-15, gRPC preflight lock regression CI repair", "md_PLAN.html#autotoc_md244", null ],
      [ "Handoff — 2026-11-15, reject stale gRPC streams after robot state replacement", "md_PLAN.html#autotoc_md245", null ],
      [ "Handoff — 2026-11-15, gRPC live-smoke double-Finish correction", "md_PLAN.html#autotoc_md246", null ],
      [ "Handoff — 2026-11-15, atomic gRPC stream state preflight", "md_PLAN.html#autotoc_md247", null ],
      [ "Handoff — 2026-11-15, gRPC transport state removal regression", "md_PLAN.html#autotoc_md248", null ],
      [ "Handoff — 2026-11-15, same-pointer transport generation revocation", "md_PLAN.html#autotoc_md249", null ],
      [ "Handoff — 2026-11-16, deterministic v2 VelocityGate safety regression", "md_PLAN.html#autotoc_md250", null ],
      [ "Handoff — 2026-11-16, v2 velocity numeric and monotonic-clock regression", "md_PLAN.html#autotoc_md251", null ],
      [ "Handoff — 2026-11-16, watchdog monotonic-clock rollback fail-closed", "md_PLAN.html#autotoc_md252", null ],
      [ "Handoff — 2026-11-16, concurrent transport/watchdog VelocityGate isolation", "md_PLAN.html#autotoc_md253", null ],
      [ "Handoff — 2026-11-16, detached gRPC server address lifetime", "md_PLAN.html#autotoc_md254", null ],
      [ "Handoff — 2026-11-16, failed gRPC server startup guard", "md_PLAN.html#autotoc_md255", null ],
      [ "Handoff — 2026-11-16, live gRPC cancellation/reconnect regression", "md_PLAN.html#autotoc_md256", null ],
      [ "Handoff — 2026-11-16, cancelled gRPC command admission", "md_PLAN.html#autotoc_md257", null ],
      [ "Handoff — 2026-11-16, fail-closed generic cmd_vel DDS publisher", "md_PLAN.html#autotoc_md258", null ],
      [ "Handoff — 2026-11-16, generic gRPC velocity fail-closed", "md_PLAN.html#autotoc_md259", null ],
      [ "Handoff — 2026-11-16, cancelled gRPC stream status correctness", "md_PLAN.html#autotoc_md260", null ],
      [ "Handoff — 2026-11-16, operator transport null-state and non-finite RPC regressions", "md_PLAN.html#autotoc_md261", null ],
      [ "Handoff — 2026-11-16, ROS2 fail-closed regression repair", "md_PLAN.html#autotoc_md262", null ],
      [ "Handoff — 2026-11-17, endpoint DDS fail-closed regression alignment", "md_PLAN.html#autotoc_md263", null ],
      [ "Handoff — 2026-11-17, malformed replacement lease regression", "md_PLAN.html#autotoc_md264", null ],
      [ "Handoff — 2026-11-17, gRPC half-close transport-generation revocation", "md_PLAN.html#autotoc_md265", null ],
      [ "Handoff — 2026-11-17, non-finite streaming motion admission", "md_PLAN.html#autotoc_md266", null ],
      [ "Handoff — 2026-11-17, transport shutdown state invalidation", "md_PLAN.html#autotoc_md267", null ],
      [ "Handoff — 2026-11-17, remove raw operator actuator output and stale stream commands", "md_PLAN.html#autotoc_md268", null ],
      [ "Handoff — 2026-11-17, v2-only fail-closed migration", "md_PLAN.html#autotoc_md269", null ],
      [ "Handoff — 2026-11-17, fail-closed transport CI correction", "md_PLAN.html#autotoc_md270", null ],
      [ "Handoff — 2026-11-17, emergency stop and stream cancellation", "md_PLAN.html#autotoc_md271", null ],
      [ "Handoff — 2026-11-17, enforce v2-only motion boundary and restore ROS build", "md_PLAN.html#autotoc_md272", null ],
      [ "Handoff — 2026-11-17, leased DDS path and fail-closed CI assertions", "md_PLAN.html#autotoc_md273", null ],
      [ "Handoff — 2026-11-17, failed stream/DDS delivery", "md_PLAN.html#autotoc_md274", null ],
      [ "Handoff — 2026-11-17 13:xx CET, v2-only stream smoke correction", "md_PLAN.html#autotoc_md275", null ],
      [ "Handoff — 2026-11-17 14:24 CET, fail-closed stream/DDS errors", "md_PLAN.html#autotoc_md276", null ],
      [ "Handoff — 2026-11-17 15:xx CET, stream I/O failure propagation", "md_PLAN.html#autotoc_md277", null ],
      [ "Handoff — 2026-11-17, v2 velocity authorization envelope (schema only)", "md_PLAN.html#autotoc_md278", null ],
      [ "Handoff — 2026-11-18, lease lifetime safety gate", "md_PLAN.html#autotoc_md279", null ],
      [ "Handoff — 2026-11-18, explicit lease duration call-site repair", "md_PLAN.html#autotoc_md280", null ],
      [ "Handoff — 2026-11-18, DDS motion/stop serialization", "md_PLAN.html#autotoc_md281", null ],
      [ "Handoff — 2026-11-18, remove unreachable legacy velocity paths", "md_PLAN.html#autotoc_md282", null ],
      [ "Handoff — 2026-11-18 07:24 CET, generic ROS2 Twist default and joystick button bounds", "md_PLAN.html#autotoc_md283", null ],
      [ "Handoff — 2026-11-18 08:25 CET, joystick light-button bounds correction", "md_PLAN.html#autotoc_md284", null ],
      [ "Handoff — 2026-11-18 09:xx CET, generic actuator motion isolation", "md_PLAN.html#autotoc_md285", null ],
      [ "Handoff — 2026-11-18 10:24 CET, operator gRPC stream generation isolation", "md_PLAN.html#autotoc_md286", null ],
      [ "Handoff — 2026-11-18 11:xx CET, map/pose/zone robot-rebind isolation", "md_PLAN.html#autotoc_md287", null ],
      [ "Handoff — 2026-11-19, map payload stream isolation", "md_PLAN.html#autotoc_md288", null ],
      [ "Handoff — 2026-11-19 04:25 CET, map-stream CI regression repair", "md_PLAN.html#autotoc_md289", null ],
      [ "Handoff — 2026-11-19 06:xx CET, ZoneStream revision propagation", "md_PLAN.html#autotoc_md290", [
        [ "2026-11-21 — transient gRPC stream factory reconnect (cross-repo handoff)", "md_PLAN.html#autotoc_md291", null ],
        [ "2026-11-21 — ROS velocity topic alias guard", "md_PLAN.html#autotoc_md292", null ],
        [ "2026-11-21 — resolved ROS velocity publisher alias guard", "md_PLAN.html#autotoc_md293", null ]
      ] ],
      [ "Handoff — 2026-11-22 02:25 CET, fail-closed robot descriptor validation", "md_PLAN.html#autotoc_md294", null ],
      [ "Handoff — 2026-11-22, initial OccupancyGrid readiness", "md_PLAN.html#autotoc_md295", null ],
      [ "Handoff — 2026-11-22, MapStream loopback fixture correction", "md_PLAN.html#autotoc_md296", null ],
      [ "Handoff — 2026-11-22, OccupancyGrid loopback payload validation", "md_PLAN.html#autotoc_md297", null ],
      [ "Handoff — 2026-11-22 06:24 CET, OccupancyGrid protobuf smoke compile repair", "md_PLAN.html#autotoc_md298", null ],
      [ "Handoff — 2026-11-22, guarded velocity DDS axis regression", "md_PLAN.html#autotoc_md299", null ],
      [ "Handoff — 2026-11-22 21:xx CET, local velocity axis allowlist validation", "md_PLAN.html#autotoc_md300", null ],
      [ "Handoff — 2026-11-23, pose presence across stream", "md_PLAN.html#autotoc_md301", null ],
      [ "Handoff — 2026-11-23, PoseStream CI regression correction", "md_PLAN.html#autotoc_md302", null ],
      [ "Handoff — 2026-11-23, ZoneStream presence-safe snapshot", "md_PLAN.html#autotoc_md303", null ],
      [ "Handoff — 2026-11-23, OccupancyGrid payload integrity", "md_PLAN.html#autotoc_md304", null ],
      [ "Handoff — 2026-11-23, real-peer map fixture CI repair", "md_PLAN.html#autotoc_md305", [
        [ "2026-11-23 map metadata hardening", "md_PLAN.html#autotoc_md306", null ],
        [ "2026-11-23 — MapStream nonpositive resolution guard", "md_PLAN.html#autotoc_md307", null ]
      ] ],
      [ "Handoff — 2026-11-23, map-resolution CI regression repair", "md_PLAN.html#autotoc_md308", null ],
      [ "Handoff — 2026-12-04, authorized transport acceptance slice", "md_PLAN.html#autotoc_md309", null ],
      [ "Handoff — 2026-12-04, operator feature parity and stale video", "md_PLAN.html#autotoc_md310", null ],
      [ "Handoff — 2026-12-04, authenticated map/pose/zones", "md_PLAN.html#autotoc_md311", null ],
      [ "Handoff — 2026-12-04, map session reconnect and stale pose", "md_PLAN.html#autotoc_md312", null ],
      [ "Handoff — 2026-12-04, typed navigation acknowledgements", "md_PLAN.html#autotoc_md313", null ],
      [ "Handoff — 2026-12-04, operator Qt map and video feedback", "md_PLAN.html#autotoc_md314", null ],
      [ "Handoff — 2026-12-04, exact CI and safe stand start", "md_PLAN.html#autotoc_md315", null ],
      [ "Handoff — 2026-12-06, owner-requested stick deadman for simulation", "md_PLAN.html#autotoc_md316", [
        [ "Follow-up — 2026-12-06, per-profile 6-DoF motion axis mapping", "md_PLAN.html#autotoc_md317", null ],
        [ "Follow-up — 2026-12-06, local config survives CMake reconfigure", "md_PLAN.html#autotoc_md318", null ]
      ] ],
      [ "Handoff — 2026-12-09, Connect button invites a robot by IP (plaintext discovery)", "md_PLAN.html#autotoc_md319", null ],
      [ "Handoff — 2026-12-11, draft PR #7 battery telemetry hardening", "md_PLAN.html#autotoc_md320", null ],
      [ "Handoff — 2026-12-11, draft PR #8 base and zones hardening", "md_PLAN.html#autotoc_md321", null ],
      [ "Handoff — 2026-12-09, insecure control for plaintext robots; navigation failure reasons", "md_PLAN.html#autotoc_md322", null ],
      [ "Handoff — 2026-12-13, concurrency/lifetime review fixes (two review passes)", "md_PLAN.html#autotoc_md323", null ],
      [ "Handoff — 2026-12-13, AddressSanitizer CI job", "md_PLAN.html#autotoc_md324", null ],
      [ "Handoff — 2026-12-13, development moves to dev", "md_PLAN.html#autotoc_md325", null ],
      [ "Handoff — 2026-12-21, operator speech (TTS)", "md_PLAN.html#autotoc_md326", null ],
      [ "2026-12-22 — Tracked zone renaming and operator speech", "md_PLAN.html#autotoc_md327", null ],
      [ "2026-12-22 — Paired CI for zone labels and speech", "md_PLAN.html#autotoc_md328", null ]
    ] ],
    [ "Amur Core", "md_README.html", [
      [ "Requirements:", "md_README.html#autotoc_md330", null ],
      [ "Sensors of robot:", "md_README.html#autotoc_md331", null ],
      [ "Controls of Robot:", "md_README.html#autotoc_md332", null ],
      [ "Experimental RC API v2 capability discovery (feature branch)", "md_README.html#autotoc_md333", null ],
      [ "Linux AppImage", "md_README.html#autotoc_md334", null ]
    ] ],
    [ "Namespaces", "namespaces.html", [
      [ "Namespace List", "namespaces.html", "namespaces_dup" ],
      [ "Namespace Members", "namespacemembers.html", [
        [ "All", "namespacemembers.html", null ],
        [ "Functions", "namespacemembers_func.html", null ],
        [ "Variables", "namespacemembers_vars.html", null ],
        [ "Typedefs", "namespacemembers_type.html", null ],
        [ "Enumerations", "namespacemembers_enum.html", null ],
        [ "Enumerator", "namespacemembers_eval.html", null ]
      ] ]
    ] ],
    [ "Classes", "annotated.html", [
      [ "Class List", "annotated.html", "annotated_dup" ],
      [ "Class Index", "classes.html", null ],
      [ "Class Hierarchy", "hierarchy.html", "hierarchy" ],
      [ "Class Members", "functions.html", [
        [ "All", "functions.html", "functions_dup" ],
        [ "Functions", "functions_func.html", "functions_func" ],
        [ "Variables", "functions_vars.html", "functions_vars" ],
        [ "Typedefs", "functions_type.html", null ],
        [ "Enumerations", "functions_enum.html", null ],
        [ "Enumerator", "functions_eval.html", null ],
        [ "Related Functions", "functions_rela.html", null ]
      ] ]
    ] ],
    [ "Files", "files.html", [
      [ "File List", "files.html", "files_dup" ],
      [ "File Members", "globals.html", [
        [ "All", "globals.html", null ],
        [ "Functions", "globals_func.html", null ],
        [ "Typedefs", "globals_type.html", null ],
        [ "Enumerations", "globals_enum.html", null ],
        [ "Macros", "globals_defs.html", null ]
      ] ]
    ] ]
  ] ]
];

var NAVTREEINDEX =
[
"amurcore_8cpp.html",
"classConfigProcessor.html",
"classMapWidget.html#ad9fa6fa2470875460387444efa28df79",
"classVJoystickAdapter.html#adb85711b6b4ea7c19657564c0640fc98",
"joystickprofile_8cpp.html#a2e4dfbc0e657f80732d70b3356a359a4",
"md_PLAN.html#autotoc_md297",
"structJoyState.html#ab44efe2e2efa7ea72b34d242f3310d5d"
];

var SYNCONMSG = 'click to disable panel synchronisation';
var SYNCOFFMSG = 'click to enable panel synchronisation';