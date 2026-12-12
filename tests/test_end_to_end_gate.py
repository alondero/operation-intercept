"""End-to-end integration gate composition contract."""

import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
if str(ROOT) not in sys.path:
    sys.path.insert(0, str(ROOT))


def test_gate_plan_runs_static_differential_python_and_rendering_gates_once():
    from scripts import end_to_end_gate

    steps = end_to_end_gate.plan_steps(repeat=2)
    labels = [step.label for step in steps]
    assert labels == [
        "build",
        "strict-freeze source markers",
        "stub audit",
        "host seam audit",
        "asm differential suite",
        "machine-lifted differential suite",
        "repository Python tests",
        "scene rendering matrix",
        "release package and smoke",
        "end-to-end scenario slice 1/2",
        "end-to-end scenario slice 2/2",
    ]


def test_scenario_selection_covers_boot_gameplay_rendering_sound_timing_pacing_and_persistence():
    from scripts import end_to_end_gate

    selection = end_to_end_gate.SCENARIO_SELECTION
    for test_name in (
        "test_scripted_input_passes_ship_configuration_and_fires",
        "test_scripted_collision_destroys_enemy_and_scores",
        "test_scripted_sound_playback_writes_ordered_events_and_wav",
        "test_input_latency_trace_measures_keydown_to_player_velocity",
        "test_explicit_frame_pacing_caps_main_loop_without_changing_state",
        "test_changed_preference_is_written_and_reloaded_across_processes",
    ):
        assert test_name in selection


def test_gate_report_is_explicitly_a_narrow_regression_contract():
    from scripts import end_to_end_gate

    report = end_to_end_gate.base_report(repeat=2)
    assert report["gate_kind"] == "machine-lifted-end-to-end-integration"
    assert report["authenticity_eligible"] is False
    assert report["repeat"] == 2
    assert report["evidence_chain"]["frame_pacing"]["host_scheduler"] == "--pace-frames 60"
    assert report["evidence_chain"]["frame_pacing"]["interactive_wall_clock_delivery"] is True
    assert report["evidence_chain"]["release_packaging"]["passed"] is False
