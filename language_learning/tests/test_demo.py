"""Run with python -m unittest discover -s language_learning/tests -v."""

import copy
import json
import re
import sys
import tempfile
import unittest
from pathlib import Path

TOOLS = Path(__file__).resolve().parents[1] / "tools"
sys.path.insert(0, str(TOOLS))
import build_demo as demo
import validate
import opening
import ui
import easy_chat
import battle
import field_templates
import field_dictionary
import graphic_labels
import trainer_eyes
import profile_sync
import context_catalog
import review_queue
import adaptive_selector
import adaptive_plan
import learner_dashboard
import session_watcher
import setup_mgba_runtime


class LessonTests(unittest.TestCase):
    def setUp(self):
        start, self.glyphs = demo.load_font()
        self.latin = demo.load_charmap()
        self.russian = demo.russian_mapping(self.latin, self.glyphs)

    def test_both_real_lessons_generate_deterministically(self):
        first = demo.generate()
        self.assertEqual(first, demo.generate())
        for language in ("Ru", "De"):
            for kind in ("Text", "Hint", "Words"):
                self.assertIn(f"LearnerLesson_{language}{kind}::", first)

    def test_rom_counter_snapshot_updates_external_profile(self):
        profile = validate.load(demo.ROOT / "language_learning/profiles/sample-learner.json")
        snapshot = {
            "schema_version": 2, "source_id": "sample-sapphire-save",
            "selected_language": "de", "cefr": "B1",
            "exposure_count": 40, "dictionary_count": 10,
            "last_exposure_context": 12, "last_dictionary_context": 9,
            "session_id": "test-session",
            "events": [
                {"sequence": 1, "kind": "exposure", "context": 1, "delta": 1,
                 "selected_language": "ru", "cefr": "A1",
                 "captured_at": "2026-10-14T21:59:58Z"},
                {"sequence": 2, "kind": "dictionary", "context": 0x1000, "delta": 1,
                 "selected_language": "de", "cefr": "B1",
                 "captured_at": "2026-10-14T21:59:59Z"},
            ],
            "captured_at": "2026-10-14T22:00:00Z",
        }
        updated = profile_sync.merge(profile, snapshot)
        self.assertEqual("de", updated["selected_language"])
        self.assertEqual({"cefr": "B1", "internal": 40}, updated["current_learner_difficulty"])
        self.assertEqual(0.25, updated["rom_learning"]["dictionary_rate"])
        self.assertEqual(12, updated["rom_learning"]["last_exposure_context"])
        self.assertEqual(9, updated["rom_learning"]["last_dictionary_context"])
        self.assertEqual(2, updated["rom_learning"]["event_cursors"]["test-session"])
        opening_words = context_catalog.load()[1]["words"]["ru"]
        field_words = context_catalog.load()[0x1000]["words"]["de"]
        self.assertTrue(all(updated["activity_vocabulary"][word["id"]]["exposure_count"] == 1 for word in opening_words))
        self.assertTrue(all(updated["activity_vocabulary"][word["id"]]["dictionary_requests"] == 1 for word in field_words))
        opening_state = updated["activity_vocabulary"][opening_words[0]["id"]]
        self.assertEqual(0.25, opening_state["mastery"])
        self.assertEqual("2026-10-15T21:59:58Z", opening_state["next_review"])
        self.assertEqual("learning", opening_state["srs"]["state"])
        field_state = updated["activity_vocabulary"][field_words[0]["id"]]
        self.assertEqual(0.0, field_state["mastery"])
        self.assertEqual("2026-10-15T21:59:59Z", field_state["next_review"])
        self.assertFalse(any(word["id"] in updated["activity_vocabulary"]
                             for word in context_catalog.load()[1]["words"]["de"]))
        repeated = profile_sync.merge(updated, snapshot)
        self.assertEqual(updated["activity_vocabulary"], repeated["activity_vocabulary"])
        rewound = dict(snapshot, exposure_count=39)
        with self.assertRaisesRegex(ValueError, "moved backwards"):
            profile_sync.merge(updated, rewound)
        self.assertEqual(39, profile_sync.merge(updated, rewound, allow_reset=True)["rom_learning"]["exposure_count"])

    def test_authored_exposure_advances_adaptive_game_progress(self):
        profile = validate.load(demo.ROOT / "language_learning/profiles/sample-learner.json")
        last_context = len(opening.load()["dialogues"])
        snapshot = {
            "schema_version": 2, "source_id": "progress-test-save",
            "selected_language": "ru", "cefr": "A1",
            "exposure_count": 1, "dictionary_count": 0,
            "last_exposure_context": last_context, "last_dictionary_context": 0,
            "session_id": "progress-test-session",
            "events": [{
                "sequence": 1, "kind": "exposure", "context": last_context, "delta": 1,
                "selected_language": "ru", "cefr": "A1",
                "captured_at": "2026-10-15T12:00:00Z",
            }],
            "captured_at": "2026-10-15T12:00:01Z",
        }
        updated = profile_sync.merge(profile, snapshot)
        final_sequence = max(entry["progress"]["sequence"] for entry in
                             validate.load(demo.ROOT / "language_learning/integration/dialogue_catalog.json")["dialogues"]
                             if entry["source"]["kind"] == "script_hook")
        self.assertEqual("arrival", updated["game_progress"]["chapter"])
        self.assertEqual(final_sequence, updated["game_progress"]["sequence"])
        repeated = profile_sync.merge(updated, snapshot)
        self.assertEqual(final_sequence, repeated["game_progress"]["sequence"])

    def test_mgba_exporter_reads_reserved_learner_variables(self):
        source = (demo.ROOT / "language_learning/mgba/export_learner_snapshot.lua").read_text(encoding="utf-8")
        self.assertIn("local SAVE_BLOCK1 = 0x02025734", source)
        self.assertIn("local VARS_OFFSET = 0x1340", source)
        for variable in ("0x40F0", "0x40F1", "0x40F5", "0x40F6", "0x40F7", "0x40F8"):
            self.assertIn(variable, source)
        self.assertIn("emu:read16(SAVE_BLOCK1 + VARS_OFFSET", source)
        self.assertIn('callbacks:add("savedataUpdated", poll)', source)
        self.assertIn('callbacks:add("frame", poll)', source)
        self.assertIn('"session_id": %s', source)
        self.assertIn('"events": [', source)
        self.assertIn('"schema_version": 2', source)
        self.assertIn('"selected_language": %s, "cefr": %s', source)
        self.assertNotIn("emu:write", source)
        self.assertIn('local backupPath = OUTPUT_PATH .. ".bak"', source)
        self.assertIn('os.rename(OUTPUT_PATH, backupPath)', source)
        self.assertIn('os.rename(backupPath, OUTPUT_PATH)', source)
        self.assertNotIn('os.remove(OUTPUT_PATH)', source)

        opening_source = (demo.ROOT / "language_learning/tools/opening.py").read_text(encoding="utf-8")
        self.assertIn("VAR_LEARNER_LAST_EXPOSURE_CONTEXT, VAR_LEARNER_DICTIONARY_CONTEXT", opening_source)
        self.assertIn("VAR_LEARNER_LAST_DICTIONARY_CONTEXT, VAR_LEARNER_DICTIONARY_CONTEXT", opening_source)

    def test_mgba_adaptive_loader_only_writes_reserved_override(self):
        source = (demo.ROOT / "language_learning/mgba/apply_adaptive_plan.lua").read_text(encoding="utf-8")
        self.assertIn("local VAR_CONTEXT = 0x40F3", source)
        self.assertIn("local VAR_ADAPTIVE_VARIANT = 0x40F9", source)
        self.assertIn("loadfile(PLAN_PATH)", source)
        self.assertIn('callbacks:add("frame", poll)', source)
        self.assertEqual(1, source.count("emu:write16("))
        self.assertIn("emu:write16(address(VAR_ADAPTIVE_VARIANT), value)", source)

    def test_mgba_runtime_setup_generates_one_launcher_and_watcher(self):
        profile = validate.load(demo.ROOT / "language_learning/profiles/sample-learner.json")
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            profile_path = root / "learner profile.json"
            output = root / "runtime folder"
            profile_path.write_text(json.dumps(profile), encoding="utf-8")
            files = setup_mgba_runtime.configure(
                profile_path, output, python_executable=Path("C:/Python/python.exe")
            )
            launcher = files["launcher"].read_text(encoding="utf-8")
            exporter = (output / "export_learner_snapshot.lua").read_text(encoding="utf-8")
            adaptive = (output / "apply_adaptive_plan.lua").read_text(encoding="utf-8")
            watcher = files["watcher"].read_text(encoding="utf-8")
        self.assertEqual(2, launcher.count("dofile("))
        self.assertIn("learner-snapshot.json", exporter)
        self.assertIn('local SOURCE_ID = "sample-learner"', exporter)
        self.assertIn("adaptive-runtime.lua", adaptive)
        self.assertIn('"C:\\Python\\python.exe"', watcher)
        self.assertNotIn("\n\n", watcher)
        for option in ("--review-output", "--dashboard-output",
                       "--variant-output", "--runtime-output"):
            self.assertIn(option, watcher)

    def test_review_queue_prioritizes_due_context_vocabulary(self):
        profile = validate.load(demo.ROOT / "language_learning/profiles/sample-learner.json")
        words = context_catalog.load()[1]["words"]["ru"][:2]
        profile["activity_vocabulary"] = {
            words[0]["id"]: {
                "lemma": words[0]["lemma"], "english_gloss": words[0]["english_gloss"],
                "mastery": 0.25, "exposure_count": 1, "dictionary_requests": 0,
                "last_seen": "2026-10-13T12:00:00Z", "next_review": "2026-10-14T12:00:00Z",
                "srs": {"state": "learning", "interval_days": 1, "ease": 2.3, "lapses": 0},
            },
            words[1]["id"]: {
                "lemma": words[1]["lemma"], "english_gloss": words[1]["english_gloss"],
                "mastery": 0.4, "exposure_count": 2, "dictionary_requests": 1,
                "last_seen": "2026-10-14T12:00:00Z", "next_review": "2026-10-16T12:00:00Z",
                "srs": {"state": "learning", "interval_days": 2, "ease": 2.2, "lapses": 0},
            },
        }
        now = review_queue._timestamp("2026-10-15T12:00:00Z")
        due = review_queue.build(profile, now=now)
        self.assertEqual(1, due["due_count"])
        self.assertEqual([words[0]["id"]], [card["word_id"] for card in due["cards"]])
        self.assertEqual(1, due["cards"][0]["context_id"])
        self.assertEqual("authored_dialogue", due["cards"][0]["context_kind"])
        self.assertEqual(1, due["cards"][0]["days_overdue"])
        all_cards = review_queue.build(profile, now=now, include_upcoming=True)
        self.assertEqual([True, False], [card["is_due"] for card in all_cards["cards"]])

    def test_profile_sync_can_atomically_emit_review_queue(self):
        profile = validate.load(demo.ROOT / "language_learning/profiles/sample-learner.json")
        snapshot = {
            "schema_version": 1, "source_id": "queue-test-save",
            "selected_language": "ru", "cefr": "A2",
            "exposure_count": 1, "dictionary_count": 0,
            "last_exposure_context": 1, "last_dictionary_context": 0,
            "session_id": "queue-test-session",
            "events": [{
                "sequence": 1, "kind": "exposure", "context": 1, "delta": 1,
                "captured_at": "2026-10-14T12:00:00Z",
            }],
            "captured_at": "2026-10-16T12:00:00Z",
        }
        with tempfile.TemporaryDirectory() as directory:
            profile_path = Path(directory) / "profile.json"
            snapshot_path = Path(directory) / "snapshot.json"
            queue_path = Path(directory) / "review-queue.json"
            dashboard_path = Path(directory) / "dashboard.html"
            variant_path = Path(directory) / "adaptive-plan.json"
            runtime_path = Path(directory) / "adaptive-runtime.lua"
            profile_path.write_text(json.dumps(profile), encoding="utf-8")
            snapshot_path.write_text(json.dumps(snapshot), encoding="utf-8")
            updated = profile_sync.synchronize(
                profile_path, snapshot_path, review_output=queue_path,
                dashboard_output=dashboard_path, variant_output=variant_path,
                runtime_output=runtime_path,
            )
            saved = json.loads(profile_path.read_text(encoding="utf-8"))
            queue = json.loads(queue_path.read_text(encoding="utf-8"))
            dashboard = dashboard_path.read_text(encoding="utf-8")
            plan = json.loads(variant_path.read_text(encoding="utf-8"))
            runtime = runtime_path.read_text(encoding="utf-8")
        self.assertEqual(updated, saved)
        self.assertEqual("A2", queue["cefr"])
        self.assertGreater(queue["due_count"], 0)
        self.assertTrue(all(card["is_due"] for card in queue["cards"]))
        self.assertIn('<html lang="ru">', dashboard)
        self.assertIn("Прогресс в языке", dashboard)
        self.assertIn("A2", dashboard)
        self.assertEqual("ru", plan["selected_language"])
        self.assertEqual("A2", plan["cefr"])
        self.assertEqual(plan["selection_count"], len(plan["selections"]))
        self.assertGreater(plan["selection_count"], 0)
        self.assertTrue(all(item["source_symbol"] for item in plan["selections"]))
        self.assertTrue(all(item["context_id"] for item in plan["selections"]))
        self.assertIn("return {", runtime)
        self.assertIn("selections = {", runtime)

    def test_adaptive_plan_selects_every_unlocked_authored_scene(self):
        profile = validate.load(demo.ROOT / "language_learning/profiles/sample-learner.json")
        profile["current_learner_difficulty"] = {"cefr": "B1", "internal": 40}
        profile["game_progress"] = {"chapter": "arrival", "sequence": 0xFFF, "flags": []}
        pack = validate.load(demo.ROOT / "language_learning/language_packs/ru/pack.json")
        catalogue = validate.load(
            demo.ROOT / "language_learning/integration/dialogue_catalog.json"
        )
        plan = adaptive_plan.build(
            pack, profile, catalogue,
            now=review_queue._timestamp("2026-10-15T12:00:00Z"),
        )
        authored_count = len(opening.load()["dialogues"])
        self.assertEqual(authored_count, plan["eligible_dialogue_count"])
        self.assertEqual(authored_count, plan["selection_count"])
        self.assertEqual(authored_count, len({item["dialogue_id"] for item in plan["selections"]}))
        self.assertTrue(all(item["selected_language"] == "ru"
                            for item in plan["selections"]))
        self.assertEqual(set(range(1, authored_count + 1)),
                         {item["context_id"] for item in plan["selections"]})
        runtime = adaptive_plan.render_lua(plan)
        self.assertIn("[1] = 2,", runtime)

    def test_adaptive_selector_respects_language_level_and_progress(self):
        pack = validate.load(demo.ROOT / "language_learning/language_packs/ru/pack.json")
        profile = validate.load(demo.ROOT / "language_learning/profiles/sample-learner.json")
        dialogue_id = "littleroot.player_house.mom.welcome.001"
        simple = adaptive_selector.select(pack, profile, dialogue_id)
        self.assertEqual("simple", simple["variant_id"])
        advanced = copy.deepcopy(profile)
        advanced["current_learner_difficulty"] = {"cefr": "B1", "internal": 40}
        expanded = adaptive_selector.select(pack, advanced, dialogue_id)
        self.assertEqual("connected", expanded["variant_id"])
        self.assertEqual("some_dictionary_help", expanded["adaptation_reason"])
        wrong_language = copy.deepcopy(profile)
        wrong_language["selected_language"] = "de"
        with self.assertRaisesRegex(ValueError, "does not match"):
            adaptive_selector.select(pack, wrong_language, dialogue_id)
        before_arrival = copy.deepcopy(profile)
        before_arrival["game_progress"]["sequence"] = 0
        with self.assertRaisesRegex(ValueError, "no dialogue variant"):
            adaptive_selector.select(pack, before_arrival, dialogue_id)

    def test_adaptive_selector_uses_context_activity_to_reduce_support_level(self):
        pack = validate.load(demo.ROOT / "language_learning/language_packs/ru/pack.json")
        profile = validate.load(demo.ROOT / "language_learning/profiles/sample-learner.json")
        profile["current_learner_difficulty"] = {"cefr": "B1", "internal": 40}
        profile["vocabulary"] = {}
        profile["activity_vocabulary"] = {
            "opening.Welcome.ru.1": {
                "lemma": "привет", "english_gloss": "hello", "mastery": 0.2,
                "exposure_count": 4, "dictionary_requests": 3,
                "last_seen": "2026-10-15T12:00:00Z", "next_review": "2026-10-15T12:00:00Z",
                "srs": {"state": "learning", "interval_days": 1, "ease": 2.3, "lapses": 0},
            }
        }
        selected = adaptive_selector.select(
            pack, profile, "littleroot.player_house.mom.welcome.001",
            now=review_queue._timestamp("2026-10-16T12:00:00Z"),
        )
        self.assertEqual("simple", selected["variant_id"])
        self.assertEqual(40, selected["base_internal_difficulty"])
        self.assertEqual(5, selected["effective_internal_difficulty"])
        self.assertEqual("frequent_dictionary_help", selected["adaptation_reason"])
        self.assertEqual(1, selected["due_vocabulary_count"])
        self.assertEqual(0.2, selected["average_known_mastery"])

    def test_adaptive_selector_uses_overall_help_rate_conservatively(self):
        pack = validate.load(demo.ROOT / "language_learning/language_packs/de/pack.json")
        profile = validate.load(demo.ROOT / "language_learning/profiles/sample-learner.json")
        profile["selected_language"] = "de"
        profile["current_learner_difficulty"] = {"cefr": "B1", "internal": 40}
        profile["vocabulary"] = {}
        profile["activity_vocabulary"] = {}
        profile["rom_learning"]["exposure_count"] = 20
        profile["rom_learning"]["dictionary_count"] = 12
        profile["rom_learning"]["dictionary_rate"] = 0.6
        selected = adaptive_selector.select(
            pack, profile, "littleroot.player_house.mom.welcome.001"
        )
        self.assertEqual("connected", selected["variant_id"])
        self.assertEqual(20, selected["effective_internal_difficulty"])
        self.assertEqual("high_overall_dictionary_use", selected["adaptation_reason"])

    def test_adaptive_opening_pack_covers_connected_early_scenes(self):
        catalogue = validate.load(
            demo.ROOT / "language_learning/integration/dialogue_catalog.json"
        )
        connected = {
            entry["id"] for entry in catalogue["dialogues"]
            if entry["source"]["kind"] == "script_hook"
        }
        self.assertEqual(len(opening.load()["dialogues"]), len(connected))
        authored_symbols = {entry["base_symbol"] for entry in opening.load()["dialogues"]}
        authored_ids = {entry["id"] for entry in opening.load()["dialogues"]}
        connected_symbols = {
            entry["source"]["base_text_symbol"] for entry in catalogue["dialogues"]
            if entry["source"]["kind"] == "script_hook"
        }
        self.assertEqual(authored_symbols, connected_symbols)
        self.assertEqual(authored_ids, {
            entry["source"]["authored_id"] for entry in catalogue["dialogues"]
            if entry["source"]["kind"] == "script_hook"
        })
        for tag in ("ru", "de"):
            pack = validate.load(
                demo.ROOT / f"language_learning/language_packs/{tag}/pack.json"
            )
            dialogues = {entry["dialogue_id"]: entry for entry in pack["dialogues"]}
            self.assertEqual(connected, set(dialogues))
            for dialogue in dialogues.values():
                difficulties = [variant["internal_difficulty"]
                                for variant in dialogue["variants"]]
                if len(dialogue["variants"]) == 3:
                    self.assertEqual([5, 20, 40], difficulties)
                    self.assertEqual(["A1", "A2", "B1"],
                                     [variant["cefr"] for variant in dialogue["variants"]])

        tv_dialogue = "littleroot.player_house.mom.next_door.011"
        for tag in ("ru", "de"):
            pack = validate.load(
                demo.ROOT / f"language_learning/language_packs/{tag}/pack.json"
            )
            dialogue = next(item for item in pack["dialogues"]
                            if item["dialogue_id"] == tv_dialogue)
            self.assertEqual(["shared"], [item["id"] for item in dialogue["variants"]])

        object_dialogue = "littleroot.player_room.notebook.013"
        for tag in ("ru", "de"):
            pack = validate.load(
                demo.ROOT / f"language_learning/language_packs/{tag}/pack.json"
            )
            dialogue = next(item for item in pack["dialogues"]
                            if item["dialogue_id"] == object_dialogue)
            self.assertEqual(["simple", "connected", "natural"],
                             [item["id"] for item in dialogue["variants"]])

        for tag, word_id, dictionary_form in (
                ("ru", "ru.issledovanie", None),
                ("de", "de.forschung", "die Forschung")):
            pack = validate.load(
                demo.ROOT / f"language_learning/language_packs/{tag}/pack.json"
            )
            word = next(item for item in pack["vocabulary"] if item["id"] == word_id)
            if dictionary_form is not None:
                self.assertEqual(dictionary_form, word["dictionary_form"])

        german = validate.load(
            demo.ROOT / "language_learning/language_packs/de/pack.json"
        )
        home = next(item for item in german["vocabulary"]
                    if item["id"] == "de.zuhause_noun")
        self.assertEqual("das Zuhause", home["dictionary_form"])

        route_sign = next(item for item in catalogue["dialogues"]
                          if item["id"] == "littleroot.route_sign.001")
        self.assertEqual("script_hook", route_sign["source"]["kind"])
        self.assertEqual("Route101_Text_16D349",
                         route_sign["source"]["base_text_symbol"])

        challenge_variants = []
        for tag, dialogue_id in (
                ("ru", "route103.may.challenge.059"),
                ("de", "route103.brendan.challenge.060")):
            pack = validate.load(
                demo.ROOT / f"language_learning/language_packs/{tag}/pack.json"
            )
            dialogue = next(item for item in pack["dialogues"]
                            if item["dialogue_id"] == dialogue_id)
            challenge_variants.append([item["id"] for item in dialogue["variants"]])
        self.assertEqual(challenge_variants[0], challenge_variants[1])
        self.assertIn(challenge_variants[0],
                      (["shared"], ["simple", "connected", "natural"]))

        for tag, word_id, article in (
                ("ru", "ru.podarok", None),
                ("de", "de.geschenk", "das Geschenk"),
                ("de", "de.reihenfolge", "die Reihenfolge")):
            pack = validate.load(
                demo.ROOT / f"language_learning/language_packs/{tag}/pack.json"
            )
            word = next(item for item in pack["vocabulary"] if item["id"] == word_id)
            if article is not None:
                self.assertEqual(article, word["dictionary_form"])

    def test_adaptive_selector_reaches_natural_room_dialogue(self):
        pack = validate.load(demo.ROOT / "language_learning/language_packs/de/pack.json")
        profile = validate.load(demo.ROOT / "language_learning/profiles/sample-learner.json")
        profile["selected_language"] = "de"
        profile["current_learner_difficulty"] = {"cefr": "B1", "internal": 40}
        profile["game_progress"] = {"chapter": "arrival", "sequence": 5, "flags": []}
        selected = adaptive_selector.select(
            pack, profile, "littleroot.player_house.mom.room.005"
        )
        self.assertEqual("natural", selected["variant_id"])
        self.assertEqual("B1", selected["cefr"])
        self.assertIn("Schreibtisch", selected["text"])

    def test_dashboard_is_localized_and_escapes_profile_content(self):
        profile = validate.load(demo.ROOT / "language_learning/profiles/sample-learner.json")
        profile["profile_id"] = '<script>alert("x")</script>'
        word = context_catalog.load()[1]["words"]["ru"][0]
        profile["activity_vocabulary"] = {
            word["id"]: {
                "lemma": word["lemma"], "english_gloss": word["english_gloss"],
                "mastery": 0.25, "exposure_count": 1, "dictionary_requests": 0,
                "last_seen": "2026-10-13T12:00:00Z", "next_review": "2026-10-14T12:00:00Z",
                "srs": {"state": "learning", "interval_days": 1, "ease": 2.3, "lapses": 0},
            },
        }
        page = learner_dashboard.render(
            profile, now=review_queue._timestamp("2026-10-15T12:00:00Z"),
        )
        self.assertIn('<html lang="ru">', page)
        self.assertIn("Прогресс в языке", page)
        self.assertIn(word["lemma"], page)
        self.assertIn("aria-valuenow=\"25\"", page)
        self.assertNotIn("<script>", page)
        self.assertIn("&lt;script&gt;", page)
        german = copy.deepcopy(profile)
        german["selected_language"] = "de"
        german["activity_vocabulary"] = {}
        self.assertIn("Sprachfortschritt", learner_dashboard.render(german))

    def test_session_watcher_only_syncs_changed_snapshots(self):
        profile = validate.load(demo.ROOT / "language_learning/profiles/sample-learner.json")
        snapshot = {
            "schema_version": 1, "source_id": "watcher-test-save",
            "selected_language": "de", "cefr": "B2",
            "exposure_count": 1, "dictionary_count": 1,
            "last_exposure_context": 1, "last_dictionary_context": 1,
            "session_id": "watcher-test-session",
            "events": [{
                "sequence": 1, "kind": "exposure", "context": 1, "delta": 1,
                "captured_at": "2026-10-14T12:00:00Z",
            }],
            "captured_at": "2026-10-14T12:00:01Z",
        }
        with tempfile.TemporaryDirectory() as directory:
            profile_path = Path(directory) / "profile.json"
            snapshot_path = Path(directory) / "snapshot.json"
            queue_path = Path(directory) / "queue.json"
            dashboard_path = Path(directory) / "dashboard.html"
            variant_path = Path(directory) / "variants.json"
            runtime_path = Path(directory) / "adaptive-runtime.lua"
            profile_path.write_text(json.dumps(profile), encoding="utf-8")
            snapshot_path.write_text(json.dumps(snapshot), encoding="utf-8")
            first, changed = session_watcher.sync_changed(
                profile_path, snapshot_path, None,
                review_output=queue_path, dashboard_output=dashboard_path,
                variant_output=variant_path,
                runtime_output=runtime_path,
            )
            second, repeated = session_watcher.sync_changed(
                profile_path, snapshot_path, first,
                review_output=queue_path, dashboard_output=dashboard_path,
                variant_output=variant_path,
                runtime_output=runtime_path,
            )
            saved = json.loads(profile_path.read_text(encoding="utf-8"))
            dashboard = dashboard_path.read_text(encoding="utf-8")
            variants = json.loads(variant_path.read_text(encoding="utf-8"))
            runtime = runtime_path.read_text(encoding="utf-8")
        self.assertTrue(changed)
        self.assertFalse(repeated)
        self.assertEqual(first, second)
        self.assertEqual("de", saved["selected_language"])
        self.assertEqual("B2", saved["current_learner_difficulty"]["cefr"])
        self.assertIn('<html lang="de">', dashboard)
        self.assertEqual("de", variants["selected_language"])
        self.assertIn("selections = {", runtime)

    def test_activity_contexts_resolve_to_stable_vocabulary(self):
        contexts = context_catalog.load()
        authored_count = len(opening.load()["dialogues"])
        field_count = len(field_dictionary.load())
        self.assertEqual(authored_count + field_count, len(contexts))
        self.assertEqual(set(range(1, authored_count + 1)),
                         {key for key in contexts if key < 0x1000})
        self.assertEqual(set(range(0x1000, 0x1000 + field_count)),
                         {key for key in contexts if key >= 0x1000})
        self.assertEqual("authored_dialogue", contexts[1]["kind"])
        self.assertEqual("field_dictionary", contexts[0x1000]["kind"])
        identifiers = []
        for context in contexts.values():
            self.assertEqual({"ru", "de"}, set(context["words"]))
            for words in context["words"].values():
                self.assertTrue(words)
                identifiers.extend(word["id"] for word in words)
        self.assertEqual(len(identifiers), len(set(identifiers)))
        self.assertTrue(all(identifier.startswith(("opening.", "field.")) for identifier in identifiers))

    def test_russian_round_trip_and_font_restoration(self):
        phrase = "Привет! Добро пожаловать домой!"
        codes = demo.encode(phrase, self.russian)
        reverse = {value: key for key, value in self.russian.items()}
        self.assertEqual(phrase, "".join(reverse[code] for code in codes))
        encoded = demo.message([phrase], self.russian, self.glyphs, 0)
        self.assertEqual([0xFC, 0x16, 0xFC, 0x06, 0], encoded[:5])
        self.assertEqual([0xFC, 7, 0xFF], encoded[-3:])
        self.assertNotIn(0xFF, encoded[:-1])

    def test_german_special_characters_use_existing_glyphs(self):
        self.assertEqual([0xF1, 0xF2, 0xF3, 0xF4, 0xF5, 0xF6, 0x15], demo.encode("ÄÖÜäöüß", self.latin))

    def test_definition_separator_uses_corrected_semicolon_and_space(self):
        welcome = next(e for e in opening.load()['dialogues'] if e['id'] == 'Welcome')
        self.assertIn(['дом', 'home; house'], welcome['words']['ru'])
        self.assertEqual([0x36, self.latin[' ']], demo.encode('; ', self.latin))
        for font in (0, 3):
            data = demo.message(['home; house'], self.latin, {}, font)
            self.assertIn(0x36, data)
            if font == 3:
                self.assertIn(bytes([0xFC, 6, 0, 0x36, 0xFC, 6, 3, 0]), bytes(data))
        self.assertEqual(16, len(demo.encode_glyph(demo.SEMICOLON_ROWS)))

    def test_full_russian_alphabet_uses_only_unused_codes(self):
        alphabet = 'АБВГДЕЁЖЗИЙКЛМНОПРСТУФХЦЧШЩЪЫЬЭЮЯ'
        self.assertEqual(set(alphabet + alphabet.lower()), set(self.glyphs))
        codes = [self.russian[c] for c in self.glyphs]
        self.assertEqual(len(codes), len(set(codes)))
        self.assertFalse(set(codes) & set(self.latin.values()))
        self.assertTrue(all(0 < c < 0xF0 for c in codes))

    def test_german_noun_dictionary_form_preserves_article(self):
        pack = validate.load(demo.ROOT / 'language_learning/language_packs/de/pack.json')
        item = next(word for word in pack['vocabulary'] if word['id'] == 'de.haus')
        self.assertEqual('das Haus: house', demo.dictionary_entry(item))
        phrase = next(word for word in pack['vocabulary'] if word['id'] == 'de.zuhause')
        self.assertTrue(demo.dictionary_entry(phrase).startswith('zu Hause:'))

    def test_opening_hooks_cover_both_houses_and_keep_base_text(self):
        paths = ['data/scripts/players_house.inc',
                 'data/maps/LittlerootTown/scripts.inc',
                 'data/maps/LittlerootTown_BrendansHouse_1F/scripts.inc',
                 'data/maps/LittlerootTown_MaysHouse_1F/scripts.inc']
        paths += ['data/scripts/tv.inc', 'data/maps/LittlerootTown_BrendansHouse_2F/scripts.inc',
                  'data/maps/LittlerootTown_MaysHouse_2F/scripts.inc',
                  'data/maps/LittlerootTown_ProfessorBirchsLab/scripts.inc',
                  'data/maps/Route101/scripts.inc', 'data/maps/Route102/scripts.inc',
                  'data/maps/Route103/scripts.inc', 'data/maps/Route104/scripts.inc',
                  'data/maps/Route104_MrBrineysHouse/scripts.inc',
                  'data/maps/Route116/scripts.inc',
                  'data/maps/RusturfTunnel/scripts.inc',
                  'data/maps/DewfordTown/scripts.inc',
                  'data/maps/DewfordTown_House1/scripts.inc',
                  'data/maps/DewfordTown_House2/scripts.inc',
                  'data/maps/DewfordTown_PokemonCenter_1F/scripts.inc',
                  'data/maps/DewfordTown_Gym/scripts.inc',
                  'data/maps/DewfordTown_Hall/scripts.inc',
                  'data/maps/GraniteCave_1F/scripts.inc',
                  'data/maps/GraniteCave_StevensRoom/scripts.inc',
                  'data/maps/Route105/scripts.inc',
                  'data/maps/Route106/scripts.inc',
                  'data/maps/Route107/scripts.inc',
                  'data/maps/Route108/scripts.inc',
                  'data/maps/Route109/scripts.inc',
                  'data/maps/Route109_SeashoreHouse/scripts.inc',
                  'data/maps/Route110/scripts.inc',
                  'data/maps/SlateportCity/scripts.inc',
                  'data/maps/SlateportCity_OceanicMuseum_1F/scripts.inc',
                  'data/maps/SlateportCity_SternsShipyard_1F/scripts.inc',
                  'data/maps/SlateportCity_OceanicMuseum_2F/scripts.inc',
                  'data/maps/Route104_PrettyPetalFlowerShop/scripts.inc',
                  'data/maps/PetalburgWoods/scripts.inc',
                  'data/maps/RustboroCity/scripts.inc',
                  'data/maps/RustboroCity_PokemonSchool/scripts.inc',
                  'data/maps/RustboroCity_CuttersHouse/scripts.inc',
                  'data/maps/RustboroCity_DevonCorp_1F/scripts.inc',
                  'data/maps/RustboroCity_DevonCorp_2F/scripts.inc',
                  'data/maps/RustboroCity_DevonCorp_3F/scripts.inc',
                  'data/maps/RustboroCity_Gym/scripts.inc',
                  'data/maps/RustboroCity_House1/scripts.inc',
                  'data/maps/RustboroCity_House2/scripts.inc',
                  'data/maps/RustboroCity_House3/scripts.inc',
                  'data/maps/RustboroCity_Flat1_1F/scripts.inc',
                  'data/maps/RustboroCity_Flat1_2F/scripts.inc',
                  'data/maps/RustboroCity_Flat2_1F/scripts.inc',
                  'data/maps/RustboroCity_Flat2_2F/scripts.inc',
                  'data/maps/RustboroCity_Flat2_3F/scripts.inc',
                  'data/maps/RustboroCity_Mart/scripts.inc',
                  'data/maps/RustboroCity_PokemonCenter_1F/scripts.inc',
                  'data/event_scripts.s']
        petalburg_areas = ('PetalburgCity', 'PetalburgCity_Gym',
                           'PetalburgCity_House1', 'PetalburgCity_House2',
                           'PetalburgCity_Mart', 'PetalburgCity_PokemonCenter_1F',
                           'PetalburgCity_WallysHouse')
        paths += [f'data/maps/{area}/scripts.inc' for area in petalburg_areas]
        paths += [str(path.relative_to(demo.ROOT)) for path in
                  (demo.ROOT / 'data/maps').glob('Route110_TrickHouse*/scripts.inc')]
        mauville_areas = ('MauvilleCity', 'MauvilleCity_Gym', 'MauvilleCity_House1',
                          'MauvilleCity_House2', 'MauvilleCity_Mart',
                          'MauvilleCity_PokemonCenter_1F', 'MauvilleCity_BikeShop',
                          'MauvilleCity_GameCorner')
        paths += [f'data/maps/{area}/scripts.inc' for area in mauville_areas]
        route_111_112_areas = ('Route111', 'Route111_OldLadysRestStop',
                               'Route111_WinstrateFamilysHouse', 'Route112',
                               'Route112_CableCarStation')
        paths += [f'data/maps/{area}/scripts.inc' for area in route_111_112_areas]
        volcano_areas = ('MtChimney', 'MtChimney_CableCarStation',
                         'JaggedPass', 'FieryPath')
        paths += [f'data/maps/{area}/scripts.inc' for area in volcano_areas]
        lavaridge_areas = ('LavaridgeTown', 'LavaridgeTown_Gym_1F',
                           'LavaridgeTown_Gym_B1F', 'LavaridgeTown_HerbShop',
                           'LavaridgeTown_House', 'LavaridgeTown_Mart',
                           'LavaridgeTown_PokemonCenter_1F')
        paths += [f'data/maps/{area}/scripts.inc' for area in lavaridge_areas]
        fallarbor_areas = ('Route113', 'Route113_GlassWorkshop', 'FallarborTown',
                           'FallarborTown_House1', 'FallarborTown_House2',
                           'FallarborTown_Mart', 'FallarborTown_PokemonCenter_1F',
                           'FallarborTown_ContestLobby', 'FallarborTown_ContestHall',
                           'Route114', 'Route114_FossilManiacsHouse',
                           'Route114_FossilManiacsTunnel', 'Route114_LanettesHouse',
                           'MeteorFalls_1F_1R', 'MeteorFalls_1F_2R')
        paths += [f'data/maps/{area}/scripts.inc' for area in fallarbor_areas]
        weather_areas = ('Route118', 'Route119', 'Route119_House',
                         'Route119_WeatherInstitute_1F',
                         'Route119_WeatherInstitute_2F')
        paths += [f'data/maps/{area}/scripts.inc' for area in weather_areas]
        fortree_areas = ('FortreeCity', 'FortreeCity_DecorationShop',
                         'FortreeCity_Gym', 'FortreeCity_House1',
                         'FortreeCity_House2', 'FortreeCity_House3',
                         'FortreeCity_House4', 'FortreeCity_House5',
                         'FortreeCity_Mart', 'FortreeCity_PokemonCenter_1F',
                         'Route120')
        paths += [f'data/maps/{area}/scripts.inc' for area in fortree_areas]
        mt_pyre_areas = ('Route121', 'Route121_SafariZoneEntrance', 'Route122',
                         'Route123', 'Route123_BerryMastersHouse', 'MtPyre_1F',
                         'MtPyre_2F', 'MtPyre_3F', 'MtPyre_4F', 'MtPyre_5F',
                         'MtPyre_6F', 'MtPyre_Exterior', 'MtPyre_Summit',
                         'SafariZone_Northeast', 'SafariZone_Northwest',
                         'SafariZone_RestHouse', 'SafariZone_Southeast',
                         'SafariZone_Southwest')
        paths += [f'data/maps/{area}/scripts.inc' for area in mt_pyre_areas]
        lilycove_areas = ('AquaHideout_1F', 'AquaHideout_B1F', 'AquaHideout_B2F',
                          'LilycoveCity', 'LilycoveCity_ContestHall',
                          'LilycoveCity_ContestLobby', 'LilycoveCity_CoveLilyMotel_1F',
                          'LilycoveCity_CoveLilyMotel_2F',
                          'LilycoveCity_DepartmentStore_1F',
                          'LilycoveCity_DepartmentStore_2F',
                          'LilycoveCity_DepartmentStore_3F',
                          'LilycoveCity_DepartmentStore_4F',
                          'LilycoveCity_DepartmentStore_5F',
                          'LilycoveCity_DepartmentStoreElevator',
                          'LilycoveCity_DepartmentStoreRooftop', 'LilycoveCity_Harbor',
                          'LilycoveCity_House1', 'LilycoveCity_House2',
                          'LilycoveCity_House3', 'LilycoveCity_House4',
                          'LilycoveCity_LilycoveMuseum_1F',
                          'LilycoveCity_LilycoveMuseum_2F',
                          'LilycoveCity_MoveDeletersHouse',
                          'LilycoveCity_PokemonCenter_1F',
                          'LilycoveCity_PokemonTrainerFanClub')
        paths += [f'data/maps/{area}/scripts.inc' for area in lilycove_areas]
        mossdeep_areas = ('Route124', 'Route124_DivingTreasureHuntersHouse',
                          'MossdeepCity', 'MossdeepCity_GameCorner_1F',
                          'MossdeepCity_GameCorner_B1F', 'MossdeepCity_Gym',
                          'MossdeepCity_House1', 'MossdeepCity_House2',
                          'MossdeepCity_House3', 'MossdeepCity_House4',
                          'MossdeepCity_Mart', 'MossdeepCity_PokemonCenter_1F',
                          'MossdeepCity_PokemonCenter_2F',
                          'MossdeepCity_SpaceCenter_1F',
                          'MossdeepCity_SpaceCenter_2F',
                          'MossdeepCity_StevensHouse',
                          'ShoalCave_HighTideEntranceRoom',
                          'ShoalCave_HighTideInnerRoom',
                          'ShoalCave_LowTideEntranceRoom',
                          'ShoalCave_LowTideIceRoom',
                          'ShoalCave_LowTideInnerRoom',
                          'ShoalCave_LowTideLowerRoom',
                          'ShoalCave_LowTideStairsRoom')
        paths += [f'data/maps/{area}/scripts.inc' for area in mossdeep_areas]
        ocean_areas = ('Route125', 'Route126', 'Route127', 'Route128',
                       'SeafloorCavern_Room1', 'SeafloorCavern_Room3',
                       'SeafloorCavern_Room4', 'SeafloorCavern_Room9',
                       'Underwater_SeafloorCavern')
        paths += [f'data/maps/{area}/scripts.inc' for area in ocean_areas]
        sootopolis_areas = ('SootopolisCity', 'SootopolisCity_Gym_1F',
                            'SootopolisCity_Gym_B1F', 'SootopolisCity_House1',
                            'SootopolisCity_House2', 'SootopolisCity_House3',
                            'SootopolisCity_House4', 'SootopolisCity_House5',
                            'SootopolisCity_House6', 'SootopolisCity_House7',
                            'SootopolisCity_House8', 'SootopolisCity_Mart',
                            'SootopolisCity_PokemonCenter_1F', 'CaveOfOrigin_B4F')
        paths += [f'data/maps/{area}/scripts.inc' for area in sootopolis_areas]
        pacifidlog_areas = ('Route129', 'Route130', 'Route131', 'Route132',
                            'Route133', 'Route134', 'PacifidlogTown',
                            'PacifidlogTown_House1', 'PacifidlogTown_House2',
                            'PacifidlogTown_House3', 'PacifidlogTown_House4',
                            'PacifidlogTown_House5',
                            'PacifidlogTown_PokemonCenter_1F',
                            'SealedChamber_InnerRoom', 'SealedChamber_OuterRoom')
        paths += [f'data/maps/{area}/scripts.inc' for area in pacifidlog_areas]
        paths += [str(path.relative_to(demo.ROOT)) for path in
                  (demo.ROOT / 'data/maps').glob('AbandonedShip*/scripts.inc')]
        victory_road_areas = ('EverGrandeCity', 'EverGrandeCity_PokemonCenter_1F',
                              'EverGrandeCity_PokemonLeague', 'VictoryRoad_1F',
                              'VictoryRoad_B1F', 'VictoryRoad_B2F')
        paths += [f'data/maps/{area}/scripts.inc' for area in victory_road_areas]
        championship_areas = ('EverGrandeCity_SidneysRoom',
                              'EverGrandeCity_PhoebesRoom',
                              'EverGrandeCity_GlaciasRoom',
                              'EverGrandeCity_DrakesRoom',
                              'EverGrandeCity_ChampionsRoom',
                              'EverGrandeCity_HallOfFame')
        paths += [f'data/maps/{area}/scripts.inc' for area in championship_areas]
        battle_tower_areas = ('BattleTower_Outside', 'BattleTower_Lobby',
                              'BattleTower_BattleRoom')
        paths += [f'data/maps/{area}/scripts.inc' for area in battle_tower_areas]
        paths += [f'data/maps/{area}/scripts.inc' for area in
                  ('SSTidalCorridor', 'SSTidalRooms', 'SSTidalLowerDeck', 'SlateportCity_Harbor')]
        paths.append('data/event_scripts.s')
        paths += [str(path.relative_to(demo.ROOT)) for path in (demo.ROOT / 'data/maps').glob('OldaleTown*/scripts.inc')]
        sources = '\n'.join((demo.ROOT / path).read_text(encoding='utf-8') for path in paths)
        for entry in opening.load()['dialogues']:
            if entry.get('adaptive_translation'):
                self.assertIn(entry['base_symbol'], sources)
                continue
            self.assertIn(f"call LearnerOpening_{entry['id']}\n", sources)
            command = 'message' if entry['id'] == 'StarterGift' else 'msgbox'
            self.assertIn(f"\t{command} {entry['base_symbol']}", sources)

    def test_all_opening_text_bands_and_dictionary_compile(self):
        assembly = '\n'.join(opening.generate(self.russian, self.latin, self.glyphs))
        lines = {line.strip() for line in assembly.splitlines()}
        dialogues = opening.load()['dialogues']
        self.assertIn('LearnerOpening_OpenCurrentDictionary::', lines)
        self.assertIn('setvar VAR_LEARNER_ADAPTIVE_VARIANT, 0', lines)
        self.assertIn('delay 1', lines)
        for context_id, entry in enumerate(dialogues, 1):
            root = f"LearnerOpening_{entry['id']}"
            self.assertIn(f'setvar VAR_LEARNER_DICTIONARY_CONTEXT, {context_id}', lines)
            self.assertIn(f'goto_if_eq {root}_Dictionary', lines)
            for tag in ('ru', 'de'):
                for band in ('A1', 'A2', 'natural'):
                    self.assertIn(f"{root}_{tag}_{band}:", lines)
                self.assertIn(f'{root}_{tag}_WordsDisplay:', lines)
            self.assertIn(f'{root}_Dictionary:', lines)
        self.assertEqual(len(dialogues), len(set(range(1, len(dialogues) + 1))))

    def test_adaptive_dewford_trends_preserve_runtime_words(self):
        assembly = '\n'.join(opening.generate(self.russian, self.latin, self.glyphs))
        dialogues = opening.load()['dialogues']
        hall = [entry for entry in dialogues if entry['base_symbol'].startswith('DewfordTown_Hall_Text_')]
        self.assertTrue(hall)
        self.assertTrue(all(entry.get('adaptive_translation') for entry in hall))
        self.assertIn('0xFD, 0x02', assembly)

    def test_trainer_adaptive_translation_bridge_is_generated_and_hooked(self):
        assembly = '\n'.join(opening.generate(self.russian, self.latin, self.glyphs))
        dialogues = opening.load()['dialogues']
        self.assertIn('gLearnerAdaptiveTranslations::', assembly)
        self.assertIn('gLearnerAdaptiveTranslationCount::', assembly)
        intro = (demo.ROOT / 'src/learner_intro.inc').read_text(encoding='utf-8')
        battle = (demo.ROOT / 'src/battle_setup.c').read_text(encoding='utf-8')
        self.assertIn('Learner_SetAdaptiveTextContext', intro)
        self.assertIn('Learner_SetAdaptiveTextContext(sTrainerIntroSpeech);', battle)
        self.assertIn('Learner_SetAdaptiveTextContext(sTrainerDefeatSpeech);', battle)
        self.assertIn('compare VAR_LEARNER_DICTIONARY_REQUEST, 1', assembly)
        self.assertIn('compare VAR_LEARNER_ADAPTIVE_VARIANT, 1', assembly)
        self.assertIn('compare VAR_LEARNER_ADAPTIVE_VARIANT, 2', assembly)
        self.assertIn('compare VAR_LEARNER_ADAPTIVE_VARIANT, 3', assembly)
        self.assertIn('setvar VAR_LEARNER_DICTIONARY_REQUEST, 0', assembly)
        self.assertIn('LearnerOpening_RecordExposure::', assembly)
        self.assertIn('addvar VAR_LEARNER_EXPOSURE_COUNT, 1', assembly)
        self.assertIn('LearnerOpening_RecordDictionaryRequest::', assembly)
        self.assertIn('addvar VAR_LEARNER_DICTIONARY_COUNT, 1', assembly)
        self.assertIn('compare VAR_LEARNER_EXPOSURE_COUNT, 0xFFFF', assembly)
        self.assertIn('compare VAR_LEARNER_DICTIONARY_COUNT, 0xFFFF', assembly)
        target_pages = re.findall(r'LearnerOpening_\w+_(?:ru|de)_(?:A1|A2|natural)Text_\d+_Display:', assembly)
        self.assertTrue(target_pages)
        self.assertEqual(len(target_pages), assembly.count('\tcall LearnerOpening_RecordExposure\n'))
        for entry in dialogues:
            for tag in ('ru', 'de'):
                words = f"LearnerOpening_{entry['id']}_{tag}_Words:"
                start = assembly.index(words)
                block = assembly[start:start + 180]
                self.assertIn('LearnerOpening_RecordDictionaryRequest', block)
        # Every assembly text emitted by opening.generate is independently bounded.
        for block in assembly.split('::\n')[1:]:
            byte_lines = []
            for line in block.splitlines():
                if not line.startswith('\t.byte '):
                    break
                byte_lines.extend(line[7:].split(', '))
            if byte_lines:
                self.assertLessEqual(len(byte_lines), demo.MAX_MESSAGE_BYTES)
                self.assertEqual('0xFF', byte_lines[-1])

    def test_ferry_practice_has_matching_field_dictionaries(self):
        catalogue = validate.load(
            demo.ROOT / 'language_learning/integration/dialogue_catalog.json'
        )
        scenes = [entry['source'] for entry in catalogue['dialogues']
                  if 'ferry' in entry['tags'] and entry['id'].startswith('ferry.')]
        self.assertGreaterEqual(len(scenes), 9)
        authored = {entry['id']: entry for entry in opening.load()['dialogues']}
        dictionaries = field_dictionary.load()
        for scene in scenes:
            with self.subTest(scene=scene['authored_id']):
                entry = authored[scene['authored_id']]
                symbol = scene['base_text_symbol']
                self.assertTrue(entry['adaptive_translation'])
                self.assertEqual(symbol, entry['base_symbol'])
                self.assertEqual(entry['words'], dictionaries[symbol])

    def test_adaptive_override_is_scoped_to_its_dialogue(self):
        source = (demo.ROOT / 'src/learner_intro.inc').read_text()
        selection = source.split('const u8 *Learner_Translate(', 1)[1]
        selection = selection.split('void Learner_SetAdaptiveTextContext(', 1)[0]
        self.assertRegex(selection, r'variant = 0;\s*if \(VarGet\(VAR_LEARNER_DICTIONARY_CONTEXT\)'
                         r' == gLearnerAdaptiveTranslations\[i\]\.contextId\)\s*'
                         r'variant = VarGet\(VAR_LEARNER_ADAPTIVE_VARIANT\);')
        self.assertIn('variant = VarGet(VAR_LEARNER_LEVEL);', selection)

    def test_cave_dictionary_replay_precedes_secret_power_confirmation(self):
        symbol = 'SecretBase_Text_IndentUseSecretPower'
        dictionaries = field_dictionary.load()
        self.assertIn(symbol, dictionaries)
        cave = (demo.ROOT / 'data/scripts/secret_base.inc').read_text()
        self.assertIn(f'msgbox {symbol}, MSGBOX_YESNO\n\tcompare VAR_RESULT, NO', cave)
        standard = (demo.ROOT / 'data/scripts/std_msgbox.inc').read_text()
        yes_no = standard.split('Std_MsgboxYesNo:', 1)[1].split('\treturn', 1)[0]
        self.assertLess(yes_no.index('waitmessage'), yes_no.index('yesnobox'))

    def test_r_button_requests_current_dialogue_dictionary(self):
        source = (demo.ROOT / 'src/field_message_box.c').read_text(encoding='utf-8')
        self.assertIn('JOY_NEW(R_BUTTON)', source)
        self.assertIn('VarGet(VAR_LEARNER_DICTIONARY_CONTEXT) != 0', source)
        self.assertIn('VarSet(VAR_LEARNER_DICTIONARY_REQUEST, 1)', source)
        self.assertIn('gMain.newKeys |= A_BUTTON', source)

    def test_common_field_messages_have_contextual_dictionaries(self):
        entries = field_dictionary.load()
        self.assertGreaterEqual(len(entries), 169)
        assembly = '\n'.join(field_dictionary.generate(self.russian, self.latin, self.glyphs))
        self.assertIn('gLearnerFieldDictionaries::', assembly)
        self.assertIn(f'gLearnerFieldDictionaryCount::\n\t.2byte {len(entries)}', assembly)
        for index, (symbol, languages) in enumerate(entries.items()):
            self.assertIn(f'\t.4byte {symbol}, LearnerFieldDictionary_{index}_ru, LearnerFieldDictionary_{index}_de', assembly)
            self.assertIn(f'\t.2byte 0x{0x1000 + index:04X}, 0', assembly)
            for lemma, _ in languages['de']:
                if lemma[0].isupper():
                    self.assertRegex(lemma, r'^(der|die|das) ')

        source = (demo.ROOT / 'src/scrcmd.c').read_text(encoding='utf-8')
        self.assertIn('Learner_GetFieldDictionary(msg)', source)
        self.assertIn('LearnerWaitForFieldDictionary', source)
        self.assertIn('ShowFieldMessage(sLearnerFieldDictionaryMessage)', source)
        self.assertIn('ShowFieldMessage(sLearnerFieldDictionaryReplay)', source)
        menu_helpers = (demo.ROOT / 'src/menu_helpers.c').read_text(encoding='utf-8')
        self.assertIn('Learner_GetFieldDictionary(str)', menu_helpers)
        self.assertIn('PrintMessage(sLearnerItemDictionary', menu_helpers)
        self.assertIn('PrintMessage(sLearnerItemDictionaryReplay', menu_helpers)
        string_util = (demo.ROOT / 'src/string_util.c').read_text(encoding='utf-8')
        self.assertIn('Learner_BeginFieldDictionaryExpansion(dest, src)', string_util)
        self.assertIn('Learner_EndFieldDictionaryExpansion(sLearnerExpansionDest)', string_util)
        learner_intro = (demo.ROOT / 'src/learner_intro.inc').read_text(encoding='utf-8')
        self.assertIn('sLearnerFieldDictionaryContext = gLearnerFieldDictionaries[i].contextId', learner_intro)
        self.assertIn('VarSet(VAR_LEARNER_LAST_DICTIONARY_CONTEXT, sLearnerFieldDictionaryContext)', learner_intro)
        self.assertIn('void Learner_RecordFieldExposure(void)', learner_intro)
        self.assertIn('VarSet(VAR_LEARNER_LAST_EXPOSURE_CONTEXT, sLearnerFieldDictionaryContext)', learner_intro)
        self.assertIn('if (count != 0xFFFF)', learner_intro)
        scrcmd = (demo.ROOT / 'src/scrcmd.c').read_text(encoding='utf-8')
        item_messages = (demo.ROOT / 'src/menu_helpers.c').read_text(encoding='utf-8')
        self.assertIn('sLearnerFieldDictionaryMessage != NULL)\n    {\n        Learner_RecordFieldExposure();', scrcmd)
        self.assertIn('sLearnerItemDictionary != NULL)\n    {\n        Learner_RecordFieldExposure();', item_messages)
        wait_handler = scrcmd.split('static bool8 LearnerWaitForFieldDictionary(void)', 1)[1]
        replay = wait_handler.split('case 1:', 1)[1].split('return FALSE;', 1)[0]
        self.assertIn('sLearnerFieldDictionaryWaitState = 0;', replay)
        self.assertNotIn('Learner_RecordFieldExposure', replay)
        makefile = (demo.ROOT / 'Makefile').read_text(encoding='utf-8')
        self.assertIn('$(BUILD_DIR)/src/main_menu.o: src/learner_intro.inc', makefile)
        makefile = (demo.ROOT / 'Makefile').read_text(encoding='utf-8')
        dependency_line = next(line for line in makefile.splitlines()
                               if line.startswith('build/learner_demo/lesson.s:')
                               and 'field_templates.json' in line)
        self.assertIn('language_learning/field_dictionary.json', dependency_line)
        self.assertIn('language_learning/tools/field_dictionary.py', dependency_line)

    def test_russian_capital_baselines_and_diaeresis(self):
        for char, rows in self.glyphs.items():
            if char.isupper():
                self.assertIn('1', rows[8], char)
        self.assertEqual(self.glyphs['е'][2:], self.glyphs['ё'][2:])
        self.assertEqual('01010', self.glyphs['ё'][0])

    def test_interface_translations_compile_and_have_declarations(self):
        entries = validate.load(demo.ROOT / 'language_learning/ui.json')
        header = (demo.ROOT / 'include/learner.h').read_text(encoding='utf-8')
        assembly = '\n'.join(ui.generate(self.russian, self.latin, self.glyphs))
        for key in entries:
            self.assertIn(f'LEARNER_DECLARE({key})', header)
            for tag in ('ru', 'de'):
                self.assertIn(f'LearnerUI_{tag}_{key}::', assembly)
        self.assertEqual('Да', entries['Yes']['ru'])
        self.assertEqual('Nein', entries['No']['de'])

    def test_naming_menu_cleanup_and_pending_language(self):
        source = (demo.ROOT / 'src/main_menu.c').read_text(encoding='utf-8')
        confirm = source.split('static void Task_NewGameSpeech25(u8 taskId)\n{')[1].split('static void Task_NewGameSpeech26')[0]
        self.assertEqual(2, confirm.count('Menu_DestroyCursor();'))
        self.assertIn('Menu_BlankWindowRect(left + 1, top + 1, left + 9, top + 2);', source)
        intro = (demo.ROOT / 'src/learner_intro.inc').read_text(encoding='utf-8')
        self.assertIn('sLearnerSettingsPending ? sLearnerLanguage : VarGet(VAR_LEARNER_LANGUAGE)', intro)
        naming = (demo.ROOT / 'src/naming_screen.c').read_text(encoding='utf-8')
        self.assertIn('namingScreenDataPtr->templateNum == 0 && Learner_GetLanguage()', naming)
        self.assertIn('LEARNER_UI(Learner_GetLanguage(), YourName)', naming)

    def test_rival_branch_rechecks_gender_after_help_menu(self):
        source = (demo.ROOT / 'data/maps/LittlerootTown_MaysHouse_2F/scripts.inc').read_text(encoding='utf-8')
        between = source.split('call_if_eq RivalsHouse_2F_EventScript_May\n')[1].split('call_if_eq RivalsHouse_2F_EventScript_Brendan')[0]
        self.assertIn('checkplayergender\n', between)

    def test_town_sign_branches_and_map_buffers_stay_safe(self):
        source = (demo.ROOT / 'data/maps/LittlerootTown/scripts.inc').read_text(encoding='utf-8')
        for sign in ('PlayersHouseSignMale', 'BirchsHouseSignMale'):
            self.assertIn(f'call_if_eq LittlerootTown_EventScript_{sign}\n\t.ifdef LEARNER_DEMO\n\tcheckplayergender', source)
        popup = (demo.ROOT / 'src/map_name_popup.c').read_text(encoding='utf-8')
        self.assertIn('u8 name[20];', popup)
        self.assertIn('Learner_MapName(gMapHeader.regionMapSectionId, name)', popup)
        # Translated names are rendered from ROM, never copied into name[20].
        self.assertNotIn('StringCopy(name, Learner_', popup)

    def test_fixed_ui_and_map_text_are_bounded(self):
        sources = validate.load(demo.ROOT / 'language_learning/ui_sources.json')
        names = validate.load(demo.ROOT / 'language_learning/map_names.json')
        for collection, map_names in ((sources, False), (names, True)):
            for key, entry in collection.items():
                for tag, mapping, glyphs in [('ru', self.russian, self.glyphs), ('de', self.latin, {})]:
                    with self.subTest(key=key, tag=tag):
                        lines = demo.wrap(entry[tag], mapping, glyphs, 96 if map_names else entry['width'])
                        self.assertLessEqual(len(lines), 1 if map_names else entry['lines'])
        self.assertEqual('Wurzelheim', names['MAPSEC_LITTLEROOT_TOWN']['de'])
        self.assertEqual('Вещи', sources['SecretBaseText_ItemStorage']['ru'])

    def test_new_game_settings_committed_after_all_resets(self):
        code = (demo.ROOT / 'src/new_game.c').read_text(encoding='utf-8')
        function = code.split('void NewGameInitData(void)', 1)[1].split('#if DEBUG', 1)[0]
        self.assertLess(function.index('InitEventData();'), function.index('Learner_CommitNewGameSettings();'))
        self.assertLess(function.index('RunScriptImmediately(EventScript_ResetAllMapFlags);'), function.index('Learner_CommitNewGameSettings();'))
        intro = (demo.ROOT / 'src/learner_intro.inc').read_text(encoding='utf-8')
        for variable in ('LANGUAGE', 'LEVEL', 'MODE'):
            self.assertIn(f'VarSet(VAR_LEARNER_{variable}', intro)
        self.assertIn('sLearnerSettingsPending = FALSE;', intro)
        clock = (demo.ROOT / 'src/wallclock.c').read_text(encoding='utf-8')
        self.assertIn('LEARNER_UI(VarGet(VAR_LEARNER_LANGUAGE), ClockPrompt)', clock)
        self.assertNotIn('VarSet(VAR_LEARNER_', clock)

    def test_battle_tokens_are_native_and_reject_unknown_controls(self):
        encoded = battle.encode(r'{ATTACKING_MON}:\n{STRING 17}!\p', self.russian, 0)
        self.assertIn(bytes([0xFD, 12]), bytes(encoded))
        self.assertIn(bytes([0xFD, 17]), bytes(encoded))
        self.assertIn(bytes([0xFC, 6, 3, 0xFB, 0xFC, 6, 0]), bytes(encoded))
        with self.assertRaises((KeyError, ValueError)):
            battle.encode('{UNKNOWN_CONTROL}', self.latin, 3)
        with self.assertRaises(ValueError):
            battle.encode('{STRING 255}', self.latin, 3)
        fragment = battle.encode('Angriff', self.latin, 3, fragment=True)
        controlled = battle.encode(
            '{PLAY_SE SE_FLEE}{POKEBLOCK}{PLAY_BGM MUS_CAUGHT}', self.latin, 3)
        self.assertIn(bytes([0xFC, 0x10, 0x11, 0]), bytes(controlled))
        self.assertIn(bytes([0x55, 0x56, 0x57, 0x58, 0x59]), bytes(controlled))
        self.assertIn(bytes([0xFC, 0x0B, 0x60, 1]), bytes(controlled))
        with self.assertRaises(ValueError):
            battle.validate_line_width('x' * 26, {})
        self.assertNotIn(0xFC, fragment)
        self.assertEqual(0xFF, fragment[-1])

    def test_field_move_forgetting_keeps_timing_sound_and_runtime_names(self):
        entries = validate.load(demo.ROOT / 'language_learning/field_templates.json')
        entry = entries['gOtherText_ForgetMove123_2']
        self.assertEqual({'STR_VAR_1': 10, 'STR_VAR_2': 12}, entry['buffer_lengths'])
        for tag, mapping, glyphs, font in (
                ('ru', self.russian, self.glyphs, 0),
                ('de', self.latin, {}, 3)):
            data = field_templates.compile_text(
                entry[tag], mapping, glyphs, font, entry['widths'],
                entry['max_width'], entry['buffer_lengths'])
            self.assertIn(bytes([0xFC, 8, 32]), bytes(data))
            self.assertEqual(5, bytes(data).count(bytes([0xFC, 8, 15])))
            self.assertIn(bytes([0xFC, 16, 56, 0]), bytes(data))
            self.assertIn(bytes([0xFD, 2]), bytes(data))
            self.assertIn(bytes([0xFD, 3]), bytes(data))
        with self.assertRaises(ValueError):
            field_templates.compile_text('{PAUSE 256}', self.latin, {}, 3, {})
        with self.assertRaises(KeyError):
            field_templates.compile_text('{PLAY_SE UNKNOWN}', self.latin, {}, 3, {})

    def test_money_sprite_is_localized_and_keeps_native_size(self):
        labels = validate.load(demo.ROOT / 'language_learning/graphic_labels.json')
        self.assertEqual('ДЕНЬГИ', labels['money'][0]['ru'])
        self.assertEqual('GELD', labels['money'][0]['de'])
        for tag in ('ru', 'de'):
            rendered = graphic_labels.render('money', tag)
            self.assertEqual((32, 16), rendered.size)
            self.assertEqual(256, len(graphic_labels.tile_bytes(rendered)))
        source = (demo.ROOT / 'src/money.c').read_text(encoding='utf-8')
        self.assertIn('gLearnerMoneyTilesRu : gLearnerMoneyTilesDe', source)
        self.assertIn('LoadCompressedObjectPic(&learnerMoneySheet);', source)

    def test_phase_three_shared_screens_have_no_unclassified_text_symbols(self):
        known = set()
        for path in ('ui_sources.json', 'field_templates.json', 'ui.json'):
            known.update(validate.load(demo.ROOT / 'language_learning' / path))
        phase_sources = (
            'item_menu.c', 'item_use.c', 'pokedex.c', 'start_menu.c',
            'save_menu_util.c', 'party_menu.c', 'pokemon_summary_screen.c',
            'pokemon_storage_system.c', 'shop.c',
        )
        pattern = re.compile(
            r'\b(?:g(?:OtherText|SystemText|DexText|PCText|Text)_[A-Za-z0-9_]+'
            r'|OtherText_[A-Za-z0-9_]+|SystemText_[A-Za-z0-9_]+'
            r'|PCText_[A-Za-z0-9_]+)\b')
        referenced = set()
        for name in phase_sources:
            referenced.update(pattern.findall(
                (demo.ROOT / 'src' / name).read_text(encoding='utf-8')))
        nonlanguage = {
            'gOtherText_Comma', 'gOtherText_FemaleSymbol2', 'gOtherText_FiveQuestions',
            'gOtherText_MaleSymbol2', 'gOtherText_OneDash',
            'gOtherText_TallPlusAndRightArrow', 'gOtherText_Terminator18',
            'gOtherText_ThreeDashes2', 'gOtherText_TwoDashes',
            'gOtherText_xString1', 'SystemText_Player',
        }
        self.assertEqual(nonlanguage, referenced - known)

    def test_battle_sources_names_and_font_restore(self):
        parts, table = battle.generate(self.russian, self.latin)
        self.assertTrue(parts)
        self.assertTrue(any('gMoveNames + 13 * MOVE_SCRATCH' in row for row in table))
        ability_rows = [row for row in table if 'gAbilityNames + 13 * ABILITY_' in row]
        self.assertEqual(77, len(ability_rows))
        self.assertTrue(any('ABILITY_OVERGROW' in row for row in ability_rows))
        self.assertTrue(any('ABILITY_AIR_LOCK' in row for row in ability_rows))
        trainer_class_rows = [row for row in table if 'gTrainerClassNames + 13 * ' in row]
        self.assertEqual(58, len(trainer_class_rows))
        self.assertIn('gTrainerClassNames + 13 * 46', trainer_class_rows[46])
        names = validate.load(demo.ROOT / 'language_learning/battle_names.json')
        moves = {key for key in names if key.startswith('MOVE_')}
        move_constants = set(re.findall(
            r'^#define (MOVE_[A-Z0-9_]+) \d+$',
            (demo.ROOT / 'include/constants/moves.h').read_text(encoding='utf-8'),
            re.MULTILINE))
        move_constants.remove('MOVE_NONE')
        self.assertEqual(move_constants, moves)
        self.assertEqual(names['MOVE_FOCUS_PUNCH']['de'], 'Power-P.')
        for move in ('MOVE_CUT', 'MOVE_FLY', 'MOVE_HEADBUTT', 'MOVE_DISABLE',
                     'MOVE_SURF', 'MOVE_ICE_BEAM', 'MOVE_EARTHQUAKE',
                     'MOVE_PSYCHIC', 'MOVE_HYPNOSIS', 'MOVE_RECOVER',
                     'MOVE_LIGHT_SCREEN', 'MOVE_SELF_DESTRUCT',
                     'MOVE_DREAM_EATER', 'MOVE_TRANSFORM', 'MOVE_REST',
                     'MOVE_SUBSTITUTE', 'MOVE_AEROBLAST', 'MOVE_PROTECT',
                     'MOVE_SPIKES', 'MOVE_SANDSTORM', 'MOVE_BATON_PASS',
                     'MOVE_IRON_TAIL', 'MOVE_RAIN_DANCE', 'MOVE_SHADOW_BALL',
                     'MOVE_HELPING_HAND', 'MOVE_SUPERPOWER', 'MOVE_DIVE',
                     'MOVE_BLAZE_KICK', 'MOVE_METEOR_MASH',
                     'MOVE_WEATHER_BALL', 'MOVE_CALM_MIND',
                     'MOVE_PSYCHO_BOOST'):
            self.assertIn(move, moves)
            self.assertTrue(any(f'gMoveNames + 13 * {move}' in row for row in table))
        code = (demo.ROOT / 'src/battle_message.c').read_text(encoding='utf-8')
        self.assertIn('src = LEARNER_BATTLE(src);', code)
        self.assertIn('toCpy = LEARNER_BATTLE(toCpy);', code)
        self.assertIn('LEARNER_BATTLE(gMoveNames[T1_READ_16', code)
        self.assertIn('LEARNER_BATTLE(gTypeNames[src[srcID + 1]])', code)
        self.assertIn('LEARNER_BATTLE(gAbilityNames[src[srcID + 1]])', code)
        self.assertIn('dst[dstID++] = Learner_GetLanguage() == 1 ? 0 : 3;', code)
        # Never place longer translated names into the engine's 16-byte buffers.
        self.assertNotIn('StringCopy(gBattleTextBuff2, LEARNER_BATTLE', code)
        entries = validate.load(demo.ROOT / 'language_learning/battle.json')
        for tag in ('ru', 'de'):
            self.assertIn('{STRING 17}', entries['BattleText_OpponentUsedMove'][tag])

    def test_move_tutor_preserves_translated_move_and_type_names(self):
        code = (demo.ROOT / 'src/move_tutor_menu.c').read_text(encoding='utf-8')
        self.assertIn(
            'TUTOR_LEARNER_TEXT(gMoveNames[sMoveTutorMenu->movesToLearn[i]])', code)
        self.assertIn(
            'TUTOR_LEARNER_TEXT(gTypeNames[gBattleMoves[moveId].type])', code)
        self.assertIn('categoryName = gContestCategoryNames[gContestMoves[moveId].contestCategory]', code)
        self.assertIn('categoryName = Learner_Translate(categoryName)', code)
        templates = validate.load(demo.ROOT / 'language_learning/field_templates.json')
        categories = {'ContestString_Cool', 'ContestString_Beauty',
                      'ContestString_Cute', 'ContestString_Smart',
                      'ContestString_Tough'}
        self.assertTrue(categories.issubset(templates))
        self.assertTrue(all(templates[name]['max_width'] == 48 for name in categories))

    def test_pokenav_uses_shared_bilingual_nature_names(self):
        intro = (demo.ROOT / 'src/learner_intro.inc').read_text(encoding='utf-8')
        self.assertEqual(25, len(re.findall(r'\{LearnerUI_ru_Nature[A-Za-z]+, LearnerUI_de_Nature[A-Za-z]+\}', intro)))
        self.assertIn('const u8 *Learner_NatureName', intro)
        pokenav = (demo.ROOT / 'src/pokenav.c').read_text(encoding='utf-8')
        self.assertIn('Learner_NatureName(nature, gNatureNames[nature])', pokenav)
        summary = (demo.ROOT / 'src/pokemon_summary_screen.c').read_text(encoding='utf-8')
        self.assertIn('#define SummaryNatureText(nature) Learner_NatureName', summary)
        battle_ui = (demo.ROOT / 'src/battle_interface.c').read_text(encoding='utf-8')
        self.assertIn(
            'Learner_CopyNatureAbbreviation(nature, gNatureNames[nature], text + 6, var)',
            battle_ui)
        self.assertIn('count < maxChars', intro)
        self.assertIn('*dest = EOS;', intro)

    def test_extended_shared_battle_flows_are_bilingual(self):
        entries = validate.load(demo.ROOT / 'language_learning/battle.json')
        self.assertGreaterEqual(len(entries), 456)
        expected = (
            'BattleText_WildDoubleAppeared', 'BattleText_DoubleWantToBattle',
            'BattleText_SentOutDouble1', 'BattleText_WithdrewPoke1',
            'BattleText_GiveNickname', 'BattleText_SentToPC',
            'BattleText_AddedToDex', 'BattleText_CuredParalysis',
            'BattleText_RestoredHealth', 'BattleText_StartEvo',
            'BattleText_FinishEvo', 'BattleText_StopEvo',
            'BattleText_AvoidedAttack', 'BattleText_BecameConfused',
            'BattleText_BadlyPoisoned', 'BattleText_FrozenSolid',
            'BattleText_NoMovesLeft', 'BattleText_NoPP1',
            'BattleText_MustRecharge', 'BattleText_Paralyzed2',
            'BattleText_RestoredHPByItem', 'BattleText_AlreadyPoisoned',
            'BattleText_MoveIsDisabled', 'BattleText_HitRecoil',
            'BattleText_ProtectedItself', 'BattleText_SafeguardFaded',
            'BattleText_SandBuffeted', 'BattleText_SunIntensified',
            'BattleText_HailStricken', 'BattleText_SpikesScattered',
            'BattleText_PreventedBurn', 'BattleText_PreventedBy',
            'BattleText_UproarCantSleep', 'BattleText_SandTombTrapped',
            'BattleText_GotFreeFrom', 'BattleText_CurseLay',
            'BattleText_PerishSongFell', 'BattleText_SubTookDamage',
            'BattleText_RaisedDefense', 'BattleText_CopyStatChanges',
            'BattleText_MadeType', 'BattleText_Transformed',
            'BattleText_TookAim', 'BattleText_NaturePower',
            'BattleText_StockpiledCant', 'BattleText_HealthSapped',
            'BattleText_TryingToLearnMove', 'BattleText_DeleteMove',
            'BattleText_GroundMoveNegate', 'BattleText_MadeAsleep',
            'BattleText_StoppedWorking', 'BattleText_FlewHigh',
            'BattleText_WoreOff', 'BattleText_FatigueConfuse',
            'BattleText_PickedUpYen', 'BattleText_DestinyBondTaken',
            'BattleText_SwitchedItems', 'BattleText_GrudgeLosePP',
            'BattleText_MagicCoatBounce', 'BattleText_CantUseItems',
            'BattleText_TauntNoUse', 'BattleText_BlocksOther2',
            'BattleText_MoveForget123', 'BattleText_SafariOver',
            'BattleText_BallCaught1', 'BattleText_MenuOptionsSafari',
            'BattleText_ForgetMove', 'BattleText_SafariBalls',
            'BattleText_Win', 'BattleText_Dark',
        )
        for symbol in expected:
            self.assertEqual({'ru', 'de'}, set(entries[symbol]))
        for tag, mapping, font in (('ru', self.russian, 0), ('de', self.latin, 3)):
            fled = battle.encode(entries['BattleText_FledSingle'][tag], mapping, font)
            self.assertIn(bytes(battle.TOKENS['FLEE']), bytes(fled))
            caught = battle.encode(entries['BattleText_AddedToDex'][tag], mapping, font)
            self.assertIn(bytes([0xFD, 3]), bytes(caught))

    def test_battle_catalogue_only_omits_control_and_composition_fragments(self):
        source = (demo.ROOT / 'src/data/battle_strings_en.h').read_text(encoding='utf-8')
        symbols = set(re.findall(r'const u8 (Battle(?:Stat)?Text_\w+)\[\]', source))
        translated = set(validate.load(demo.ROOT / 'language_learning/battle.json'))
        internal = {
            'BattleText_UnknownString', 'BattleText_Terminator',
            'BattleText_Terminator2', 'BattleText_Exclamation',
            'BattleText_Exclamation2', 'BattleText_Exclamation3',
            'BattleText_Exclamation4', 'BattleText_Exclamation5',
            'BattleText_Format', 'BattleText_Format2',
            'BattleText_RightArrow', 'BattleText_Plus', 'BattleText_Dash',
            'BattleText_HighlightRed', 'BattleText_Format3',
            'BattleText_Format4', 'BattleText_Format5', 'BattleText_Format6',
            'BattleText_Format7', 'BattleText_Format8', 'BattleText_Format9',
            'BattleText_Format10', 'BattleText_Format11',
        }
        self.assertEqual(internal, symbols - translated)

    def test_briefcase_nickname_and_pause_labels_are_registered(self):
        entries = validate.load(demo.ROOT / 'language_learning/ui_sources.json')
        for name in ('OtherText_PokeName', 'gOtherText_BirchInTrouble', 'SystemText_Save', 'SystemText_BAG'):
            self.assertEqual({'ru', 'de', 'width', 'lines'}, set(entries[name]))
        self.assertLessEqual(entries['SystemText_Save']['width'], 56)

    def test_storage_and_pokedex_detail_labels_are_registered(self):
        entries = validate.load(demo.ROOT / 'language_learning/ui_sources.json')
        storage = (
            'PCText_ExitBox', 'PCText_WhatYouDo', 'PCText_ReleasePoke',
            'PCText_Deposit', 'PCText_Withdraw', 'PCText_Move',
            'PCText_Summary', 'PCText_Mark', 'PCText_Name',
            'PCText_Jump', 'PCText_Wallpaper', 'PCText_Cancel2',
        )
        for name in storage + ('gDexText_CryOf', 'gDexText_SizeComparedTo'):
            self.assertEqual({'ru', 'de', 'width', 'lines'}, set(entries[name]))
        for name in storage[3:]:
            self.assertEqual(1, entries[name]['lines'])

    def test_party_and_summary_shared_text_use_learner_translations(self):
        entries = validate.load(demo.ROOT / 'language_learning/ui_sources.json')
        party = (demo.ROOT / 'src/party_menu.c').read_text(encoding='utf-8')
        summary = (demo.ROOT / 'src/pokemon_summary_screen.c').read_text(encoding='utf-8')
        self.assertIn('PartyLearnerText(PartyMenuPromptTexts[textId])', party)
        self.assertIn('MenuPrintMessage(PartyLearnerText(message)', party)
        self.assertIn('src = SummaryLearnerText(src);', summary)
        self.assertEqual(2, summary.count('SummaryLearnerText(sPageHeaderTexts['))
        self.assertEqual(1, summary.count('SummaryCopyEnigmaItemName(itemId, gStringVar1);'))
        self.assertEqual(1, summary.count('SummaryCopyItemName(itemId, gStringVar1);'))
        self.assertIn(
            '#define SummaryCopyEnigmaItemName(itemId, dest) '
            'StringCopy(dest, ItemId_GetName(itemId))',
            summary,
        )
        self.assertIn('#define SummaryCopyItemName CopyItemName', summary)
        self.assertEqual(3, summary.count('SummaryLearnerText(gMoveNames[move])'))
        self.assertIn('#define SummaryNatureText(nature) Learner_NatureName', summary)
        intro = (demo.ROOT / 'src/learner_intro.inc').read_text(encoding='utf-8')
        self.assertEqual(25, intro.count('{LearnerUI_ru_Nature'))
        self.assertEqual(154, summary.count('case ABILITY_'))
        self.assertEqual(3, summary.count('SummaryMapName(locationMet, gStringVar1)'))
        pokemon_menu = (demo.ROOT / 'src/pokemon_menu.c').read_text(encoding='utf-8')
        self.assertIn('Learner_Translate(menuActions[order[i]].text)', pokemon_menu)
        self.assertNotIn('StringCopy(gStringVar2, gMoveNames[', party)
        for name in ('OtherText_ChoosePoke', 'OtherText_RestoreWhatMove',
                     'OtherText_PokeInfo', 'OtherText_PokeSkills',
                     'gOtherText_Attack', 'gOtherText_Defense',
                     'gOtherText_ExpPoints', 'gOtherText_NextLv',
                     'OtherText_Summary', 'OtherText_Item', 'OtherText_Mail',
                     'gOtherText_Nature', 'gOtherText_Met',
                     'gOtherText_EggObtainedInTrade'):
            self.assertIn(name, entries)
        for name in ('gOtherText_EggLongTime', 'gOtherText_EggSomeTime',
                     'gOtherText_EggSoon', 'gOtherText_EggAbout'):
            self.assertIn(name, entries)
        templates = validate.load(demo.ROOT / 'language_learning/field_templates.json')
        self.assertEqual({'ru', 'de', 'widths', 'max_width'}, set(templates['OtherText_DoWhat']))
        for name in ('gOtherText_WasGivenToHold', 'gOtherText_AlreadyHolding',
                     'gOtherText_LearnedMove', 'gOtherText_WantsToLearn',
                     'gOtherText_HPRestoredBy', 'gOtherText_WasRaised',
                     'gOtherText_ThatWillBe2', 'gOtherText_SpaceForIsFull'):
            self.assertIn(name, templates)
        ui_entries = validate.load(demo.ROOT / 'language_learning/ui.json')
        abilities = [name for name in ui_entries
                     if name.startswith('Ability') and not name.endswith('Desc')]
        self.assertEqual(77, len(abilities))
        for name in abilities:
            self.assertIn(name + 'Desc', ui_entries)
            for tag, mapping, glyphs in [('ru', self.russian, self.glyphs),
                                         ('de', self.latin, {})]:
                self.assertEqual(1, len(demo.wrap(ui_entries[name][tag], mapping, glyphs, 136)))

    def test_options_save_and_bag_paths_use_learner_translations(self):
        entries = validate.load(demo.ROOT / 'language_learning/ui_sources.json')
        option = (demo.ROOT / 'src/option_menu.c').read_text(encoding='utf-8')
        self.assertIn(
            '#if LEARNER_DEMO\nstatic u8 sLearnerOptionChoiceText[7][32];',
            option,
        )
        save = (demo.ROOT / 'src/save_menu_util.c').read_text(encoding='utf-8')
        bag = (demo.ROOT / 'src/item_menu.c').read_text(encoding='utf-8')
        option_symbols = (
            'gSystemText_OptionMenu', 'gSystemText_TextSpeed',
            'gSystemText_BattleScene', 'gSystemText_BattleStyle',
            'gSystemText_Sound', 'gSystemText_ButtonMode',
            'gSystemText_Frame', 'gSystemText_Cancel',
            'gSystemText_Slow', 'gSystemText_Mid', 'gSystemText_Fast',
            'gSystemText_On', 'gSystemText_Off', 'gSystemText_Shift',
            'gSystemText_Set', 'gSystemText_Mono', 'gSystemText_Stereo',
            'gSystemText_Type', 'gSystemText_Normal',
            'gSystemText_LR', 'gSystemText_LA',
        )
        for symbol in option_symbols:
            self.assertIn(symbol, entries)
            self.assertIn(f'OptionLearnerText({symbol})', option)
        for symbol in ('gOtherText_Player', 'gOtherText_Badges',
                       'gOtherText_Pokedex', 'gOtherText_PlayTime'):
            self.assertIn(symbol, save)
        save_ui = validate.load(demo.ROOT / 'language_learning/ui.json')
        for label, symbol in (
                ('SavePlayerLabel', 'gOtherText_Player'),
                ('SaveBadgesLabel', 'gOtherText_Badges'),
                ('SavePokedexLabel', 'gOtherText_Pokedex'),
                ('SavePlayTimeLabel', 'gOtherText_PlayTime')):
            self.assertIn(f'SaveLearnerLabelText({symbol}, {label})', save)
            self.assertIn(f'LEARNER_DECLARE({label})',
                          (demo.ROOT / 'include/learner.h').read_text(encoding='utf-8'))
            self.assertEqual(entries[symbol]['ru'], save_ui[label]['ru'])
            self.assertEqual(entries[symbol]['de'], save_ui[label]['de'])
        compact_save_labels = {
            'gOtherText_Player': ('Имя', 'Name'),
            'gOtherText_Badges': ('Значки', 'Orden'),
            'gOtherText_Pokedex': ('Покедекс', 'Dex'),
            'gOtherText_PlayTime': ('Время', 'Zeit'),
        }
        for symbol, (russian, german) in compact_save_labels.items():
            self.assertEqual(russian, entries[symbol]['ru'])
            self.assertEqual(german, entries[symbol]['de'])
            self.assertLessEqual(entries[symbol]['width'], 56)
        self.assertNotEqual('Spieler', entries['gOtherText_Player']['de'])
        self.assertNotEqual('Spielzeit', entries['gOtherText_PlayTime']['de'])
        for symbol in ('gOtherText_Walk', 'gOtherText_Check',
                       'gOtherText_BootedTM', 'gOtherText_BootedHM'):
            self.assertIn(symbol, entries)
        for symbol in ('gSystemText_SaveErrorExchangeBackup', 'gSystemText_Saving',
                       'gDexText_UnknownPoke', 'gDexText_UnknownHeight',
                       'gDexText_UnknownWeight'):
            self.assertIn(symbol, entries)
        self.assertGreaterEqual(bag.count('BagLearnerText(sItemPopupMenuActions['), 4)
        self.assertGreaterEqual(bag.count('Menu_PrintText(BagLearnerText(text)'), 2)

    def test_early_pokedex_entries_are_bilingual_and_fit(self):
        entries = validate.load(demo.ROOT / 'language_learning/ui.json')
        national_names = validate.load(demo.ROOT / 'language_learning/species_names_ru.json')
        dex_symbols = {'NidoranF': 'NIDORAN_F', 'NidoranM': 'NIDORAN_M', 'MrMime': 'MR_MIME',
                       'PorygonTwo': 'PORYGON2', 'HoOh': 'HO_OH'}
        species = tuple(sorted(name[:-10] for name in entries if name.endswith('DexPageOne')))
        self.assertGreaterEqual(len(species), 74)
        for name in species:
            for suffix in ('Kind', 'DexPageOne', 'DexPageTwo'):
                self.assertEqual({'ru', 'de'}, set(entries[name + suffix]))
            if name + 'Name' in entries:
                self.assertLessEqual(len(demo.encode(entries[name + 'Name']['ru'], self.russian)), 10)
                self.assertLessEqual(len(demo.encode(entries[name + 'Name']['de'], self.latin)), 10)
            else:
                self.assertIn(dex_symbols.get(name, name.upper()), national_names)
            for page in ('DexPageOne', 'DexPageTwo'):
                for tag, mapping, glyphs in [('ru', self.russian, self.glyphs), ('de', self.latin, {})]:
                    self.assertLessEqual(len(demo.wrap(entries[name + page][tag], mapping, glyphs, 152)), 3)
        code = (demo.ROOT / 'src/pokedex.c').read_text()
        for name in species:
            self.assertIn('NATIONAL_DEX_' + dex_symbols.get(name, name.upper()), code)
            self.assertIn(name + 'DexPageOne', code)
            self.assertIn(name + 'DexPageTwo', code)

    def test_pokedex_categories_fit_with_pokemon_suffix(self):
        entries = validate.load(demo.ROOT / 'language_learning/ui.json')
        dex_symbols = {'NidoranF': 'NIDORAN_F', 'NidoranM': 'NIDORAN_M', 'MrMime': 'MR_MIME',
                       'PorygonTwo': 'PORYGON2', 'HoOh': 'HO_OH'}
        species = tuple(name[:-4] for name in entries if name.endswith('Kind'))
        self.assertGreaterEqual(len(species), 104)
        code = (demo.ROOT / 'src/pokedex.c').read_text()
        for name in species:
            self.assertIn('NATIONAL_DEX_' + dex_symbols.get(name, name.upper()), code)
            self.assertIn(name + 'Kind', code)
            for tag, mapping, glyphs in [('ru', self.russian, self.glyphs), ('de', self.latin, {})]:
                self.assertLessEqual(len(demo.encode(entries[name + 'Kind'][tag], mapping)), 16)
                category = entries[name + 'Kind'][tag] + ' POKéMON'
                self.assertEqual(len(demo.wrap(category, mapping, glyphs, 152)), 1)

    def test_every_hoenn_dex_species_is_translated(self):
        import re
        entries = validate.load(demo.ROOT / 'language_learning/ui.json')
        constants = (demo.ROOT / 'include/constants/species.h').read_text()
        species = [name.title().replace('_', '') for name, number in
                   re.findall(r'^#define HOENN_DEX_([A-Z0-9_]+)\s+(\d+)', constants, re.M)
                   if 0 < int(number) <= 202]
        self.assertEqual(202, len(species))
        for name in species:
            for suffix in ('Name', 'Kind', 'DexPageOne', 'DexPageTwo'):
                self.assertIn(name + suffix, entries)

    def test_pokedex_descriptions_are_complete_and_distinct(self):
        import re
        entries = validate.load(demo.ROOT / 'language_learning/ui.json')
        constants = (demo.ROOT / 'include/constants/species.h').read_text()
        species = [name.title().replace('_', '').replace('Porygon2', 'PorygonTwo')
                   for name, number in
                   re.findall(r'^#define NATIONAL_DEX_([A-Z0-9_]+)\s+(\d+)', constants, re.M)
                   if 1 <= int(number) <= 386]
        self.assertEqual(386, len(species))
        for name in species:
            for suffix in ('Kind', 'DexPageOne', 'DexPageTwo'):
                self.assertIn(name + suffix, entries)
        for tag in ('ru', 'de'):
            descriptions = [value[tag] for key, value in entries.items()
                            if key.endswith(('DexPageOne', 'DexPageTwo'))]
            self.assertEqual(772, len(descriptions))
            self.assertEqual(len(descriptions), len(set(descriptions)))
            for description in descriptions:
                self.assertTrue(description.endswith(('.', '!', '?')), description)
                self.assertEqual(description.strip(), description)
                self.assertNotIn('  ', description)

    def test_pokedex_page_badge_keeps_both_digit_tiles(self):
        from PIL import Image

        with Image.open(demo.ROOT / 'graphics/pokedex/menu.png') as stock:
            for language in ('ru', 'de'):
                sheet = graphic_labels.render('dex_main', language)
                self.assertNotEqual(stock.crop((132, 56, 151, 62)).tobytes(),
                                    sheet.crop((132, 56, 151, 62)).tobytes())
                self.assertEqual(stock.crop((152, 56, 168, 64)).tobytes(),
                                 sheet.crop((152, 56, 168, 64)).tobytes())

    def test_oldale_dialogues_cover_all_local_text(self):
        import re
        entries = {entry['base_symbol'] for entry in opening.load()['dialogues']}
        for path in (demo.ROOT / 'data/maps').glob('OldaleTown*/text.inc'):
            symbols = re.findall(r'^(OldaleTown\w*Text_\w+)::', path.read_text(encoding='utf-8'), re.M)
            self.assertTrue(set(symbols) <= entries, path.name)
        # Service scripts keep their native result/animation/transaction flow.
        nurse = (demo.ROOT / 'data/scripts/pkmn_center_nurse.inc').read_text()
        self.assertIn('msgbox gText_NurseJoy_Welcome, MSGBOX_YESNO', nurse)
        town = (demo.ROOT / 'data/maps/OldaleTown/scripts.inc').read_text()
        self.assertIn('giveitem ITEM_POTION\n\tcompare VAR_RESULT, 0', town)

    def test_shop_confirmation_keeps_quantity_and_price(self):
        templates = validate.load(demo.ROOT / 'language_learning/field_templates.json')
        for tag, mapping, glyphs, font in [('ru', self.russian, self.glyphs, 0), ('de', self.latin, {}, 3)]:
            entry = templates['gOtherText_ThatWillBe']
            encoded = bytes(field_templates.compile_text(entry[tag], mapping, glyphs, font, entry['widths']))
            for token in (2, 3, 4):
                self.assertIn(bytes([0xFD, token, 0xFC, 6, font]), encoded)
            self.assertIn(0xFE, encoded)
        with self.assertRaises((KeyError, ValueError)):
            field_templates.compile_text('{PLAYER}', self.latin, {}, 3, {})
        with self.assertRaises(ValueError):
            field_templates.compile_text('{STR_VAR_1}', self.latin, {}, 3, {'STR_VAR_1': 300})

    def test_shop_text_does_not_change_global_item_buffers(self):
        code = (demo.ROOT / 'src/shop.c').read_text(encoding='utf-8')
        self.assertIn('#define Learner_CopyItemName CopyItemName', code)
        item = (demo.ROOT / 'src/item.c').read_text(encoding='utf-8')
        self.assertIn('#if LEARNER_DEMO\n    const u8 *translated = Learner_ItemText', item)
        self.assertNotRegex(item, r'gItems\[[^]]+\]\.name\s*=')
        self.assertNotRegex(item, r'gItems\[[^]]+\]\.description\s*=')
        entries = validate.load(demo.ROOT / 'language_learning/ui.json')
        for key in ('Potion', 'Antidote', 'ParaHeal', 'Awakening', 'PokeBall'):
            for tag, mapping, glyphs in [('ru', self.russian, self.glyphs), ('de', self.latin, {})]:
                self.assertEqual(1, len(demo.wrap(entries[key][tag], mapping, glyphs, 88)))

    def test_shared_item_messages_preserve_runtime_fields(self):
        entries = validate.load(demo.ROOT / 'language_learning/field_templates.json')
        expected = {'Text_ObtainedTheItem': [3], 'Text_FoundOneItem': [1, 3],
                    'Text_PutItemInPocket': [3, 4], 'gOtherText_SoldItem': [2, 3],
                    'gOtherText_WithdrewThing': [2, 3],
                    'gOtherText_HowManyYouWant': [2],
                    'gOtherText_WhatWillYouDoMail': [2],
                    'gPCText_PlayersPC': [1],
                    'gSecretBaseText_NoMoreDecor': [2],
                    'gSecretBaseText_NoMoreDecor2': [2],
                    'gSecretBaseText_WillBeDiscarded': [2],
                    'gOtherText_Coins3': [2], 'gOtherText_ContainsMove': [2],
                    'gOtherText_SnapConfusion': [2], 'gOtherText_SafariStock': [2]}
        exports = (demo.ROOT / 'data/text/obtain_item.inc').read_text()
        pc_source = (demo.ROOT / 'src/player_pc.c').read_text(encoding='utf-8')
        response = pc_source.split('static void ItemStorage_PrintItemPcResponse(u16 itemId)\n{', 1)[1].split('\n}', 1)[0]
        self.assertIn('string = Learner_Translate(string);', response)
        self.assertIn('string = ItemId_GetDescription(itemId);', response)
        self.assertIn('StringExpandPlaceholders(gStringVar4, PlayerPCLearnerText(gOtherText_WhatWillYouDoMail))', pc_source)
        shop_source = (demo.ROOT / 'src/shop.c').read_text(encoding='utf-8')
        for symbol in ('gOtherText_HowManyYouWant', 'gOtherText_ThatWillBe',
                       'gOtherText_ThatWillBe2', 'gOtherText_ThatWillBe3',
                       'gOtherText_SpaceForIsFull'):
            self.assertIn(f'StringExpandPlaceholders(gStringVar4, ShopLearnerText({symbol}))', shop_source)
        expansion_source = (demo.ROOT / 'src/string_util.c').read_text(encoding='utf-8')
        self.assertIn('src = Learner_Translate(src);', expansion_source)
        menu_source = (demo.ROOT / 'src/script_menu.c').read_text(encoding='utf-8')
        self.assertIn('Menu_PrintText(PC_MENU_TEXT(gPCText_PlayersPC)', menu_source)
        decor_source = (demo.ROOT / 'src/decoration.c').read_text(encoding='utf-8')
        for symbol in ('gSecretBaseText_NoMoreDecor', 'gSecretBaseText_NoMoreDecor2',
                       'gSecretBaseText_WillBeDiscarded'):
            self.assertIn(f'StringExpandPlaceholders(gStringVar4, {symbol})', decor_source)
        fixed_sources = validate.load(demo.ROOT / 'language_learning/ui_sources.json')
        self.assertFalse(set(expected) & set(fixed_sources))
        original_strings = (demo.ROOT / 'src/strings.c').read_text(encoding='utf-8')
        for symbol in fixed_sources:
            source = re.search(r'const u8 ' + re.escape(symbol) + r'\[\] = _\((.*?)\);',
                               original_strings, re.DOTALL)
            if source:
                self.assertNotRegex(source.group(1), r'\{(?:PLAYER|STR_VAR_[123])\}',
                                    f'{symbol} loses a live value in its fixed translation')
        for symbol, tokens in expected.items():
            entry = entries[symbol]
            if symbol.startswith('Text_'):
                self.assertIn(symbol + '::', exports)
            for tag, mapping, glyphs, font in [('ru', self.russian, self.glyphs, 0), ('de', self.latin, {}, 3)]:
                data = bytes(field_templates.compile_text(entry[tag], mapping, glyphs, font, entry['widths']))
                for token in tokens:
                    self.assertIn(bytes([0xFD, token, 0xFC, 6, font]), data)
        with self.assertRaises(ValueError):
            field_templates.compile_text('{STR_VAR_1}\\p{STR_VAR_1}\\p{STR_VAR_1}', self.latin, {}, 3, {'STR_VAR_1': 80})

    def test_graphic_labels_preserve_tiles_and_borders(self):
        from PIL import Image
        entries = validate.load(demo.ROOT / 'language_learning/graphic_labels.json')
        for kind, (path, _, size) in graphic_labels.SHEETS.items():
            with Image.open(demo.ROOT / path) as original:
                source = original.copy()
            if kind in ('storage_misc', 'summary'):
                source = source.point(lambda value: 15 - value // 17).convert('P')
            for tag in ('ru', 'de'):
                rendered = graphic_labels.render(kind, tag)
                packed = graphic_labels.tile_bytes(rendered)
                self.assertEqual(len(packed), size[0] * size[1] // 2)
                allowed = set()
                for x, y, width, height, *_ in graphic_labels.EASY_CHAT_LABELS.get(kind, ()):
                    allowed.update((px, py) for px in range(x, x + width) for py in range(y, y + height))
                for e in entries.get(kind, ()):
                    x, y = e['x'], e['y']
                    if 'bottom_x' in e:
                        allowed.update((px, py) for px in range(x, x + 24) for py in range(y, y + 8))
                        allowed.update((px, py) for px in range(e['bottom_x'], e['bottom_x'] + 24) for py in range(y + 8, y + 16))
                        continue
                    elif kind == 'bag':
                        rect = (x, y + 1, x + 64, y + 15)
                    elif kind == 'dex_search':
                        rect = (x + 5, y + 2, x + 36, y + 14)
                    elif kind == 'summary':
                        rect = (x, y, x + e['width'], y + 8)
                    else:
                        rect = (x, y, x + e['width'], y + e.get('height', 16))
                    allowed.update((px, py) for px in range(rect[0], rect[2]) for py in range(rect[1], rect[3]))
                if kind == 'dex_main':
                    allowed.update((x, 63) for x in range(4, 23))
                    allowed.update((x, y) for x in range(132, 151) for y in range(56, 62))
                for y in range(size[1]):
                    for x in range(size[0]):
                        if (x, y) not in allowed:
                            self.assertEqual(source.getpixel((x, y)), rendered.getpixel((x, y)))
                        offset = ((y // 8) * (size[0] // 8) + x // 8) * 32 + (y % 8) * 4 + (x % 8) // 2
                        self.assertEqual(rendered.getpixel((x, y)), (packed[offset] >> (4 * (x % 2))) & 15)

    def test_type_icon_labels_keep_sprite_layout_and_borders(self):
        from PIL import Image
        entries = validate.load(demo.ROOT / 'language_learning/graphic_labels.json')['type_icons']
        self.assertEqual(graphic_labels.TYPE_ICON_NAMES,
                         tuple(entry['name'] for entry in entries))
        for tag in ('ru', 'de'):
            sheet = graphic_labels.render_type_icons(tag)
            self.assertEqual((32, 16 * 23), sheet.size)
            self.assertEqual(23 * 0x100, len(graphic_labels.tile_bytes(sheet)))
            for index, entry in enumerate(entries):
                with Image.open(demo.ROOT / f'graphics/types/{entry["name"]}.png') as source:
                    icon = source.copy()
                result = sheet.crop((0, index * 16, 32, (index + 1) * 16))
                for x in range(32):
                    self.assertEqual(icon.getpixel((x, 0)), result.getpixel((x, 0)))
                    self.assertEqual(icon.getpixel((x, 15)), result.getpixel((x, 15)))
                for y in range(16):
                    self.assertEqual(icon.getpixel((0, y)), result.getpixel((0, y)))
                    self.assertEqual(icon.getpixel((31, y)), result.getpixel((31, y)))
                if entry['name'] == 'mystery':
                    self.assertEqual(icon.tobytes(), result.tobytes())
            with Image.open(demo.ROOT / 'graphics/types/fire.png') as source:
                self.assertNotEqual(source.tobytes(), sheet.crop((0, 160, 32, 176)).tobytes())
        summary = (demo.ROOT / 'src/pokemon_summary_screen.c').read_text()
        self.assertIn('gLearnerMoveTypeTilesRu : gLearnerMoveTypeTilesDe', summary)
        self.assertIn('LoadCompressedObjectPic(&sSpriteSheet_MoveTypes);', summary)

    def test_status_icon_labels_keep_party_and_summary_layout(self):
        from PIL import Image
        entries = validate.load(demo.ROOT / 'language_learning/graphic_labels.json')['status_icons']
        self.assertEqual(graphic_labels.STATUS_ICON_NAMES,
                         tuple(entry['name'] for entry in entries))
        with Image.open(demo.ROOT / 'graphics/interface/status_icons.png') as source:
            original = source.copy()
        self.assertEqual(bytes(graphic_labels.tile_bytes(original)),
                         (demo.ROOT / 'graphics/interface/status_icons.4bpp').read_bytes())
        for tag in ('ru', 'de'):
            sheet = graphic_labels.render_status_icons(tag)
            self.assertEqual((32, 56), sheet.size)
            self.assertEqual(0x380, len(graphic_labels.tile_bytes(sheet)))
            self.assertNotEqual(original.tobytes(), sheet.tobytes())
            for index in range(len(entries)):
                self.assertIn(2, [sheet.getpixel((x, y)) for y in range(index * 8 + 1, index * 8 + 7)
                                  for x in range(8, 24)])
            for y in range(56):
                for x in range(32):
                    if not (8 <= x < 24 and y % 8 in range(1, 7)):
                        self.assertEqual(original.getpixel((x, y)), sheet.getpixel((x, y)))
        party = (demo.ROOT / 'src/party_menu.c').read_text(encoding='utf-8')
        summary = (demo.ROOT / 'src/pokemon_summary_screen.c').read_text(encoding='utf-8')
        self.assertIn('gLearnerStatusIconTilesRu', party)
        self.assertIn('gLearnerStatusIconTilesRu', summary)
        self.assertIn('LZDecompressVram(gStatusGfx_Icons', party)
        self.assertIn('LoadCompressedObjectPic(&sUnknown_083C12F4);', summary)

    def test_battle_status_icons_replace_only_five_healthbox_badges(self):
        from PIL import Image
        base = demo.ROOT / 'graphics/battle_interface'
        originals = []
        for name in graphic_labels.BATTLE_STATUS_FILES:
            with Image.open(base / f'status_{name}.png') as source:
                originals.append(source.copy())
        combined = (base / 'healthbox_elements.4bpp').read_bytes()
        self.assertEqual(combined[0x15 * 32:0x24 * 32],
                         b''.join((base / f'status_{name}.4bpp').read_bytes()
                                  for name in graphic_labels.BATTLE_STATUS_FILES))
        for tag in ('ru', 'de'):
            sheet = graphic_labels.render_battle_status_icons(tag)
            self.assertEqual((24, 40), sheet.size)
            self.assertEqual(15 * 32, len(graphic_labels.tile_bytes(sheet)))
            for index, original in enumerate(originals):
                icon = sheet.crop((0, index * 8, 24, (index + 1) * 8))
                self.assertNotEqual(original.tobytes(), icon.tobytes())
                self.assertIn(2, [icon.getpixel((x, y)) for y in range(1, 7)
                                  for x in range(3, 18)])
                for y in range(8):
                    for x in range(24):
                        if not (3 <= x < 18 and 1 <= y < 7):
                            self.assertEqual(original.getpixel((x, y)), icon.getpixel((x, y)))
        battle = (demo.ROOT / 'src/battle_interface.c').read_text(encoding='utf-8')
        self.assertIn('gLearnerBattleStatusTilesRu', battle)
        self.assertIn('sStatusTileStarts[] = {0x15, 0x47, 0x56, 0x65}', battle)
        self.assertIn('a < sStatusTileStarts[i] + 15', battle)
        self.assertIn('a - sStatusTileStarts[i]', battle)
        self.assertIn('return gHealthboxElementsGfxTable[a];', battle)

    def test_area_unknown_sign_keeps_its_three_sprite_borders(self):
        from PIL import Image
        with Image.open(demo.ROOT / 'graphics/pokedex/area_unknown.png') as source:
            original = source.copy()
        for tag in ('ru', 'de'):
            rendered = graphic_labels.render_area_unknown(tag)
            self.assertEqual((32, 96), rendered.size)
            self.assertEqual(0x600, len(graphic_labels.tile_bytes(rendered)))
            self.assertNotEqual(original.tobytes(), rendered.tobytes())
            for frame in range(3):
                for y in range(32):
                    for x in range(32):
                        combined_x = x + frame * 32
                        if not (8 <= combined_x < 88 and 7 <= y < 25):
                            self.assertEqual(original.getpixel((x, y + frame * 32)),
                                             rendered.getpixel((x, y + frame * 32)))
        area = (demo.ROOT / 'src/pokedex_area_screen.c').read_text()
        self.assertIn('gLearnerAreaUnknownTilesRu', area)
        self.assertIn('LZ77UnCompWram(tiles', area)

    def test_pokedex_size_caption_uses_the_selected_language(self):
        pokedex = (demo.ROOT / 'src/pokedex.c').read_text()
        self.assertIn('StringAppend(string, DexLearnerText(gDexText_SizeComparedTo));', pokedex)

    def test_shared_item_names_and_descriptions_fit(self):
        item_source = (demo.ROOT / 'src/item.c').read_text()
        for signature in ('void CopyItemName(', 'const u8 *ItemId_GetName(',
                          'const u8 *ItemId_GetDescription('):
            body = item_source.split(signature, 1)[1].split('\n}', 1)[0]
            self.assertIn('Learner_ItemText(itemId,', body)
        self.assertIn('const u8 *description = ItemId_GetDescription(itemId);', item_source)
        code = (demo.ROOT / 'src/shop.c').read_text()
        self.assertIn('gLearnerItemTranslations[low].itemId == itemId', code)
        self.assertIn('gLearnerItemTranslations[low].descriptions[language]', code)
        entries = validate.load(demo.ROOT / 'language_learning/items.json')
        machines = ui.machine_items()
        self.assertEqual(len(machines), 58)
        self.assertFalse(set(entries) & set(machines))
        self.assertEqual(machines['ITEM_TM01_FOCUS_PUNCH']['de']['name'], 'TM01')
        self.assertEqual(machines['ITEM_TM22_SOLARBEAM']['ru']['name'], 'TM22')
        self.assertEqual(machines['ITEM_HM08_DIVE']['de']['name'], 'HM08')
        assembly = '\n'.join(ui.generate(self.russian, self.latin, self.glyphs))
        self.assertIn('gLearnerItemTranslations::', assembly)
        self.assertIn(f'gLearnerItemTranslationCount::\n\t.2byte {len(entries) + len(machines)}', assembly)
        table_items = re.findall(r'^\t\.2byte (ITEM_[A-Z0-9_]+), 0$', assembly, re.MULTILINE)
        self.assertEqual(set(table_items), set(entries) | set(machines))
        self.assertGreaterEqual(len(entries), 165)
        balls = {
            'ITEM_MASTER_BALL', 'ITEM_ULTRA_BALL', 'ITEM_GREAT_BALL',
            'ITEM_POKE_BALL', 'ITEM_SAFARI_BALL', 'ITEM_NET_BALL',
            'ITEM_DIVE_BALL', 'ITEM_NEST_BALL', 'ITEM_REPEAT_BALL',
            'ITEM_TIMER_BALL', 'ITEM_LUXURY_BALL', 'ITEM_PREMIER_BALL',
        }
        self.assertLessEqual(balls, set(entries))
        self.assertLessEqual({
            'ITEM_LAVA_COOKIE', 'ITEM_BLUE_FLUTE', 'ITEM_YELLOW_FLUTE',
            'ITEM_RED_FLUTE', 'ITEM_BLACK_FLUTE', 'ITEM_WHITE_FLUTE',
            'ITEM_BERRY_JUICE', 'ITEM_SACRED_ASH', 'ITEM_SHOAL_SALT',
            'ITEM_SHOAL_SHELL', 'ITEM_RED_SHARD', 'ITEM_BLUE_SHARD',
            'ITEM_YELLOW_SHARD', 'ITEM_GREEN_SHARD',
        }, set(entries))
        makefile = (demo.ROOT / 'Makefile').read_text()
        self.assertRegex(makefile, r'build/learner_demo/lesson\.s:.*language_learning/items\.json')
        self.assertRegex(makefile, r'build/learner_demo/lesson\.s:.*include/constants/items\.h')
        self.assertRegex(makefile, r'build/learner_demo/lesson\.s:.*src/party_menu\.c')
        constants = (demo.ROOT / 'include/constants/items.h').read_text()
        named_items = set(re.findall(r'^#define (ITEM_[A-Z0-9_]+) \d+$',
                                         constants, re.MULTILINE))
        named_items = {item for item in named_items
                       if item != 'ITEM_NONE' and not re.fullmatch(r'ITEM_[0-9A-F]{3}', item)}
        self.assertEqual(set(entries) | set(machines), named_items)
        item_ids = {item: int(number) for item, number in re.findall(
            r'^#define (ITEM_[A-Z0-9_]+) (\d+)$', constants, re.MULTILINE)}
        self.assertEqual(table_items, sorted(table_items, key=item_ids.get))
        self.assertIn('while (low < high)', code)
        key_section = constants.split('// Key Items', 1)[1].split('// TMs/HMs', 1)[0]
        key_items = set(re.findall(r'^#define (ITEM_[A-Z_0-9]+) \d+$',
                                   key_section, re.MULTILINE)) - {'ITEM_10B'}
        self.assertEqual(len(key_items), 29)
        self.assertLessEqual(key_items, set(entries))
        machine_constants = set(re.findall(r'^#define (ITEM_(?:TM|HM)\d{2}_[A-Z0-9_]+) \d+$',
                                               constants, re.MULTILINE))
        self.assertEqual(set(machines), machine_constants)
        held_section = constants.split('// hold items', 1)[1].split('// Key Items', 1)[0]
        held_items = set(re.findall(r'^#define (ITEM_(?!0)[A-Z0-9_]+) \d+$',
                                    held_section, re.MULTILINE))
        self.assertLessEqual(held_items, set(entries))
        berry_constants = set(re.findall(
            r'^#define (ITEM_[A-Z0-9_]+) \d+$',
            constants.split('#define ITEM_CHERI_BERRY', 1)[1].split('#define ITEM_0B0', 1)[0],
            re.MULTILINE))
        berry_constants.add('ITEM_CHERI_BERRY')
        self.assertEqual(len(berry_constants), 43)
        self.assertLessEqual(berry_constants, set(entries))
        for item, languages in {**entries, **machines}.items():
            self.assertRegex(constants, rf'(?m)^#define {item} \d+$')
            for tag, mapping, glyphs in [('ru', self.russian, self.glyphs), ('de', self.latin, {})]:
                self.assertEqual(len(demo.wrap(languages[tag]['name'], mapping, glyphs, 88)), 1)
                self.assertLessEqual(len(demo.wrap(languages[tag]['description'], mapping, glyphs, 104)), 2)

    def test_sprite_sheet_stream_and_loader_keep_native_size(self):
        for tag in ('ru', 'de'):
            raw = graphic_labels.tile_bytes(graphic_labels.render('dex_sprites', tag))
            stream = graphic_labels.literal_lz(raw)
            self.assertEqual(stream[0], 0x10)
            size = stream[1] | stream[2] << 8 | stream[3] << 16
            self.assertEqual(size, 0x1F00)
            decoded = []
            cursor = 4
            while len(decoded) < size:
                self.assertEqual(stream[cursor], 0)
                decoded.extend(stream[cursor + 1:cursor + 9])
                cursor += 9
            self.assertEqual(decoded, raw)
        storage = (demo.ROOT / 'src/pokemon_storage_system_2.c').read_text()
        self.assertIn('gLearnerStorageMiscTilesRu', storage)
        self.assertIn('gLearnerStorageMiscTilesDe', storage)
        party = (demo.ROOT / 'src/party_menu.c').read_text(encoding='utf-8')
        self.assertIn('gLearnerPartyMiscTilesRu', party)
        self.assertIn('gLearnerPartyMiscTilesDe', party)

    def test_bag_action_templates_keep_item_quantity_and_fit_pane(self):
        templates = validate.load(demo.ROOT / 'language_learning/field_templates.json')
        for key in ('gOtherText_OkayToThrowAwayPrompt', 'gOtherText_ThrewAwayItem', 'gOtherText_DepositedItems'):
            e = templates[key]
            self.assertEqual(e['max_width'], 104)
            for tag, mapping, glyphs, font in [('ru', self.russian, self.glyphs, 0), ('de', self.latin, {}, 3)]:
                data = bytes(field_templates.compile_text(e[tag], mapping, glyphs, font, e['widths'], e['max_width']))
                for token in (2, 3):
                    self.assertIn(bytes([0xFD, token, 0xFC, 6, font]), data)
                self.assertEqual(data.count(b'\xfe'), 1)
        code = (demo.ROOT / 'src/item_menu.c').read_text().split('static void sub_80A4A98(')[1].split('\n}\n')[0]
        self.assertIn('StringExpandPlaceholders(gStringVar4, translated)', code)
        self.assertIn('Menu_PrintTextPixelCoords(gStringVar4, 4, 104, 0)', code)

    def test_shared_display_hooks_and_new_game_only_tutorial(self):
        bag = (demo.ROOT / 'src/item_menu.c').read_text()
        self.assertIn('BagItemName(gCurrentBagPocketItemSlots[r4].itemId)', bag)
        self.assertIn('Learner_ItemText(itemId, TRUE)', bag)
        script = (demo.ROOT / 'src/scrcmd.c').read_text()
        self.assertIn('Learner_CopyItemName(itemId, sScriptStringVars[stringVarIndex])', script)
        dex = (demo.ROOT / 'src/pokedex.c').read_text()
        self.assertIn('DexLearnerText(sDexSearchColorOptions[var].title)', dex)
        settings = (demo.ROOT / 'language_learning/integration/lesson_script.inc').read_text()
        self.assertNotIn('multichoice 0, 0, MULTI_LEARNER_MODE', settings)
        self.assertIn('sLearnerMode == 1', (demo.ROOT / 'src/learner_intro.inc').read_text())

    def test_start_menu_exposes_saved_learner_progress(self):
        source = (demo.ROOT / "src/start_menu.c").read_text(encoding="utf-8")
        self.assertIn("MENU_ACTION_LEARNER_PROGRESS", source)
        self.assertIn("StartMenu_LearnerProgressCallback", source)
        self.assertIn("VAR_LEARNER_EXPOSURE_COUNT", source)
        self.assertIn("VAR_LEARNER_DICTIONARY_COUNT", source)
        self.assertIn("VarGet(VAR_LEARNER_LEVEL)", source)
        self.assertIn("VarGet(VAR_LEARNER_MODE) == 1", source)
        self.assertIn("JOY_NEW(DPAD_LEFT | DPAD_RIGHT)", source)
        self.assertIn("VarSet(VAR_LEARNER_LANGUAGE", source)
        self.assertIn("VarSet(VAR_LEARNER_LEVEL", source)
        self.assertNotIn("VarSet(VAR_LEARNER_MODE", source)
        self.assertIn("InitMenu(0, 1, 4, 2, sLearnerProgressCursor, 15)", source)
        self.assertIn("sLearnerProgressCursor = Menu_MoveCursor", source)
        self.assertIn("#else\n    AddStartMenuAction(MENU_ACTION_EXIT);", source)
        learner = source.split("#if LEARNER_DEMO", 1)[1]
        self.assertIn("Menu_EraseScreen();", learner)
        ui_data = validate.load(demo.ROOT / "language_learning/ui.json")
        for key in ("LearningMenu", "ProgressTitle", "LanguageLabel", "LanguageName",
                    "ExposureLabel", "DictionaryLabel", "IntroHelpLabel", "BackHint",
                    "ChangeHint"):
            self.assertEqual({"ru", "de"}, set(ui_data[key]))

    def test_pc_startup_and_storage_primary_menu_use_selected_language(self):
        script_menu = (demo.ROOT / 'src/script_menu.c').read_text()
        self.assertIn('Learner_Translate(Text_WhichPCShouldBeAccessed)', script_menu)
        storage = (demo.ROOT / 'src/pokemon_storage_system.c').read_text()
        self.assertIn('translatedActions[i].text = StorageLearnerText(', storage)
        self.assertGreaterEqual(storage.count('StorageLearnerText(gUnknown_083B600C['), 6)
        self.assertIn('StorageLearnerText(gPCText_PartyFull2)', storage)
        self.assertIn('StorageLearnerText(gPCText_OnlyOne)', storage)

    def test_player_pc_item_storage_and_mailbox_menus_use_selected_language(self):
        player_pc = (demo.ROOT / 'src/player_pc.c').read_text()
        self.assertIn('translatedActions[i].text = PlayerPCLearnerText(sPlayerPCMenuActions[i].text)', player_pc)
        self.assertIn('translatedActions[i].text = PlayerPCLearnerText(gPCText_ItemPCOptionsText[i].text)', player_pc)
        self.assertIn('translatedActions[i].text = PlayerPCLearnerText(gMailboxMailOptions[i].text)', player_pc)
        self.assertIn('Menu_PrintText(PlayerPCLearnerText(gPCText_Mailbox)', player_pc)
        self.assertIn('Menu_PrintText(PlayerPCLearnerText(gPCText_ItemPCOptionsText[var].text)', player_pc)
        self.assertIn('Menu_PrintText(PlayerPCLearnerText(textPtr)', player_pc)

    def test_shop_and_decoration_action_menus_use_selected_language(self):
        shop = (demo.ROOT / 'src/shop.c').read_text()
        self.assertIn('translatedActions[i].text = ShopLearnerText(sBuySellQuitMenuActions[i].text)', shop)
        self.assertEqual(shop.count('Menu_PrintItemsReordered(1, 1,'), 4)
        decoration = (demo.ROOT / 'src/decoration.c').read_text()
        self.assertIn('translatedActions[i].text = DecorationLearnerText(gUnknown_083EC604[i].text)', decoration)
        self.assertIn('DecorationLearnerText(gUnknown_083EC624[gUnknown_020388D4])', decoration)

    def test_script_choice_windows_measure_translated_labels(self):
        script_menu = (demo.ROOT / 'src/script_menu.c').read_text()
        width_helper = script_menu.rsplit('static u16 GetStringWidthInTilesForScriptMenu', 1)[1].split('\n}', 1)[0]
        self.assertIn('str = Learner_Translate(str);', width_helper)

    def test_secret_base_and_link_trade_text_is_bilingual(self):
        entries = validate.load(demo.ROOT / 'language_learning/ui_sources.json')
        templates = validate.load(demo.ROOT / 'language_learning/field_templates.json')
        required = {
            'SecretBaseText_DelRegist', 'TradeText_Cancel', 'TradeText_ChoosePoke',
            'TradeText_Summary1', 'TradeText_Trade1', 'TradeText_CancelTradePrompt',
            'TradeText_PressBToExit', 'TradeText_Summary2', 'TradeText_Trade2',
            'TradeText_LinkStandby', 'TradeText_TradeCancelled', 'TradeText_OnlyPoke',
            'TradeText_NonTradablePoke', 'TradeText_WaitingForFriend',
            'TradeText_WantToTrade', 'gTradeText_WillBeSent', 'gTradeText_ByeBye',
            'gTradeText_SentOverPoke', 'gTradeText_TakeGoodCare',
            'gTradeText_TradeOkayPrompt'
        }
        self.assertTrue(required.issubset(set(entries) | set(templates)))
        trade_notices = {
            'TradeText_LinkStandby': 104, 'TradeText_TradeCancelled': 104,
            'TradeText_OnlyPoke': 136, 'TradeText_NonTradablePoke': 136,
            'TradeText_WaitingForFriend': 104, 'TradeText_WantToTrade': 120,
        }
        for symbol, width in trade_notices.items():
            for tag, mapping, glyphs, font in (
                ('ru', self.russian, self.glyphs, 0), ('de', self.latin, {}, 3)
            ):
                with self.subTest(symbol=symbol, language=tag):
                    entry = templates[symbol]
                    self.assertLessEqual(entry['max_width'], width)
                    encoded = field_templates.compile_text(entry[tag], mapping, glyphs, font,
                                                           entry['widths'], width)
                    self.assertEqual(encoded[5:14], [0xFC, 1, 1, 0xFC, 2, 15, 0xFC, 3, 8])
                    self.assertLessEqual(encoded.count(0xFE), 1)
        battle_names = validate.load(demo.ROOT / 'language_learning/battle_names.json')
        for symbol, languages in battle_names.items():
            if symbol.startswith('MOVE_'):
                for text in languages.values():
                    self.assertLessEqual(len(text), 11, symbol)

    def test_pokeblock_case_labels_and_messages_are_bilingual(self):
        entries = validate.load(demo.ROOT / 'language_learning/ui_sources.json')
        templates = validate.load(demo.ROOT / 'language_learning/field_templates.json')
        colors = {
            'Red', 'Blue', 'Pink', 'Green', 'Yellow', 'Purple', 'Indigo',
            'Brown', 'LiteBlue', 'Olive', 'Gray', 'Black', 'White', 'Gold'
        }
        for color in colors:
            self.assertIn(f'ContestStatsText_{color}PokeBlock', entries)
        for label in ('Spicy', 'Dry', 'Sweet', 'Bitter', 'Sour', 'Tasty', 'Feel', 'StowCase'):
            self.assertIn(f'gContestStatsText_{label}', entries)
        for message in ('ThrowAwayPrompt', 'WasThrownAway', 'NormallyAte',
                        'HappilyAte', 'DisdainfullyAte'):
            self.assertIn(f'gContestStatsText_{message}', templates)

    def test_contest_result_screens_use_selected_language(self):
        entries = validate.load(demo.ROOT / 'language_learning/ui_sources.json')
        templates = validate.load(demo.ROOT / 'language_learning/field_templates.json')
        for label in ('AnnounceResults', 'PreliminaryResults', 'Round2Results'):
            self.assertIn(f'gContestText_{label}', entries)
        self.assertIn('gContestText_PokeWon', templates)
        self.assertIn('gContestText_ContestWinner', templates)
        source = (demo.ROOT / 'src/contest_link_util.c').read_text()
        self.assertGreaterEqual(source.count('ContestLearnerText(gContestText_'), 6)

    def test_contest_registration_and_ceremony_dialogue_is_bilingual(self):
        templates = validate.load(demo.ROOT / 'language_learning/field_templates.json')
        required = {
            'FallarborTown_ContestLobby_Text_1A5DFC',
            'FallarborTown_ContestLobby_Text_1A5E46',
            'FallarborTown_ContestLobby_Text_EnterWhichPokemon1',
            'LilycoveCity_ContestLobby_Text_MonNotQualifiedForRank',
            'LilycoveCity_ContestLobby_Text_EggCannotTakePart',
            'LilycoveCity_ContestLobby_Text_ConfirmContestMon',
            'LinkContestRoom1_Text_1A68F0', 'LinkContestRoom1_Text_1A6976',
            'LinkContestRoom1_Text_1A6A04', 'LinkContestRoom1_Text_1A6A1F',
            'LinkContestRoom1_Text_1A6AE1', 'LinkContestRoom1_Text_1A6AF5',
            'LinkContestRoom1_Text_1A6C06', 'LinkContestRoom1_Text_1A6C21',
            'LinkContestRoom1_Text_1A6C9D', 'LinkContestRoom1_Text_1A6D16',
            'LinkContestRoom1_Text_1A6D3C', 'LinkContestRoom1_Text_1A6D6A',
            'LinkContestRoom1_Text_1A6D96', 'LinkContestRoom1_Text_1A6DAC',
            'LinkContestRoom1_Text_1A6DC5', 'LinkContestRoom1_Text_1A6DF1',
            'LinkContestRoom1_Text_1A6E1F'
        }
        self.assertTrue(required.issubset(templates))

    def test_contest_hall_and_berry_blender_dialogue_is_bilingual(self):
        templates = validate.load(demo.ROOT / 'language_learning/field_templates.json')
        required = {
            'FallarborTown_ContestLobby_Text_1B6E63',
            'FallarborTown_ContestLobby_Text_1B6ED0',
            'FallarborTown_ContestLobby_Text_1B6F1F',
            'FallarborTown_ContestLobby_Text_1B6FF0',
            'FallarborTown_ContestLobby_Text_1B717C',
            'FallarborTown_ContestLobby_Text_1B71D2',
            'BerryBlender_Text_WhatKindOfPokeblockWillIGet',
            'FallarborTown_ContestLobby_Text_1B727C',
            'FallarborTown_ContestLobby_Text_1B7304',
            'FallarborTown_ContestLobby_Text_1B733B',
            'FallarborTown_ContestLobby_Text_1B7347',
            'FallarborTown_ContestLobby_Text_1B735A',
            'FallarborTown_ContestLobby_Text_UsedToHaveSketch',
            'FallarborTown_ContestLobby_Text_ICreateSketches',
            'FallarborTown_ContestHall_Text_DoAllRightInPreliminary',
            'FallarborTown_ContestHall_Text_MonAllTheseRibbons',
            'FallarborTown_ContestHall_Text_CantWinEverywhere',
            'FallarborTown_ContestHall_Text_SuperRankStage',
            'LilycoveCity_ContestLobby_Text_ProgressWillBeSaved',
            'LilycoveCity_ContestLobby_Text_TransmissionErrorTryAgain'
        }
        self.assertTrue(required.issubset(templates))

    def test_remaining_contest_guidance_and_registration_is_bilingual(self):
        templates = validate.load(demo.ROOT / 'language_learning/field_templates.json')
        required = {
            'LilycoveCity_ContestLobby_Text_ExplainContests',
            'LilycoveCity_ContestLobby_Text_ExplainContestTypes',
            'LilycoveCity_ContestLobby_Text_ExplainContestRanks',
            'FallarborTown_ContestLobby_Text_1A6340',
            'LilycoveCity_ContestLobby_Text_RegistrationsFromFourNeedContestPass',
            'FallarborTown_ContestLobby_Text_1A64F4',
            'FallarborTown_ContestLobby_Text_1B704A',
            'FallarborTown_ContestLobby_Text_1B742F',
            'FallarborTown_ContestLobby_Text_1B7469',
            'ContestHall_Text_OnlyRegister4Players',
            'LilycoveCity_ContestLobby_Text_Explain4PlayerContest',
            'LilycoveCity_ContestLobby_Text_YourMonIsEntryNumX',
            'LilycoveCity_ContestLobby_Text_ReceivedARibbon',
            'LilycoveCity_ContestLobby_Text_PutTheRibbonOnMon'
        }
        self.assertTrue(required.issubset(templates))

    def test_lilycove_contest_painter_and_spectators_are_bilingual(self):
        templates = validate.load(demo.ROOT / 'language_learning/field_templates.json')
        required = {
            'LilycoveCity_ContestLobby_Text_YourPokemonSpurredMeToPaint',
            'LilycoveCity_ContestLobby_Text_ShouldITakePaintingToMuseum',
            'LilycoveCity_ContestLobby_Text_IllTakePaintingToMuseum',
            'LilycoveCity_ContestLobby_Text_TakeMementoOfPainting',
            'LilycoveCity_ContestLobby_Text_TakeHomeButIdLikeToTakeToMuseum',
            'LilycoveCity_ContestLobby_Text_FineThatsTheWayItIs',
            'LilycoveCity_ContestLobby_Text_MasterRankHereICome',
            'LilycoveCity_ContestLobby_Text_WholeVarietyOfPokemonHere',
            'LilycoveCity_ContestLobby_Text_GetContestPassVerdanturf',
            'LilycoveCity_ContestLobby_Text_EyesOpenToMon',
            'LilycoveCity_ContestLobby_Text_ToughContestIsExtreme',
            'LilycoveCity_ContestLobby_Text_LavishedCareOnMon',
            'LilycoveCity_ContestLobby_Text_MadePokeblocksWithFamily'
        }
        self.assertTrue(required.issubset(templates))

    def test_lilycove_museum_first_floor_is_bilingual(self):
        templates = validate.load(demo.ROOT / 'language_learning/field_templates.json')
        required = {
            'LilycoveCity_LilycoveMuseum_1F_Text_WelcomeToLilycoveMuseum',
            'LilycoveCity_LilycoveMuseum_1F_Text_ImCuratorHaveYouViewedOurPaintings',
            'LilycoveCity_LilycoveMuseum_1F_Text_NotDisturbYouTakeYourTime',
            'LilycoveCity_LilycoveMuseum_1F_Text_HaveYouAnInterestInPaintings',
            'LilycoveCity_LilycoveMuseum_1F_Text_HonoredYoudVisitInSpiteOfThat',
            'LilycoveCity_LilycoveMuseum_1F_Text_ExcellentCanYouComeWithMe',
            'LilycoveCity_LilycoveMuseum_1F_Text_VeryOldPainting',
            'LilycoveCity_LilycoveMuseum_1F_Text_OddLandscapeFantasticScenery',
            'LilycoveCity_LilycoveMuseum_1F_Text_PaintingOfBeautifulWoman',
            'LilycoveCity_LilycoveMuseum_1F_Text_PaintingOfLegendaryPokemon',
            'LilycoveCity_LilycoveMuseum_1F_Text_PaintingOfGrassPokemon',
            'LilycoveCity_LilycoveMuseum_1F_Text_PaintingOfBerries',
            'LilycoveCity_LilycoveMuseum_Text_BirdPokemonSculptureReplica',
            'LilycoveCity_LilycoveMuseum_1F_Text_BigPokeBallCarvedFromStone',
            'LilycoveCity_LilycoveMuseum_1F_Text_StoneTabletWithAncientText',
            'UnknownString_818788B',
            'LilycoveCity_LilycoveMuseum_1F_Text_MustntForgetLoveForFineArts',
            'LilycoveCity_LilycoveMuseum_1F_Text_ThisMuseumIsInspiration',
            'LilycoveCity_LilycoveMuseum_1F_Text_ThisLadyIsPretty',
            'LilycoveCity_LilycoveMuseum_1F_Text_ThisPokemonIsAdorable',
            'LilycoveCity_LilycoveMuseum_1F_Text_HeardMuseumGotNewPaintings',
            'LilycoveCity_LilycoveMuseum_1F_Text_CuratorHasBeenCheerful',
            'LilycoveCity_LilycoveMuseum_1F_Text_AimToSeeGreatPaintings',
            'LilycoveCity_LilycoveMuseum_1F_Text_MuseumTouristDestination'
        }
        self.assertTrue(required.issubset(templates))

    def test_lilycove_museum_second_floor_is_bilingual(self):
        templates = validate.load(demo.ROOT / 'language_learning/field_templates.json')
        required = {
            'LilycoveCity_LilycoveMuseum_2F_Text_ThisIsExhibitHall',
            'LilycoveCity_LilycoveMuseum_2F_Text_ExplainExhibitHall',
            'LilycoveCity_LilycoveMuseum_2F_Text_PleaseObtainPaintingsForExhibit',
            'LilycoveCity_LilycoveMuseum_2F_Text_WishToFillExhibit',
            'LilycoveCity_LilycoveMuseum_2F_Text_ThanksAddedNewPainting',
            'LilycoveCity_LilycoveMuseum_2F_Text_ItsYouPlayer',
            'LilycoveCity_LilycoveMuseum_2F_Text_PaintingsAttractedMoreGuests',
            'LilycoveCity_LilycoveMuseum_2F_Text_TokenOfGratitude',
            'UnknownString_8188148',
            'LilycoveCity_LilycoveMuseum_2F_Text_KeepThisForYou',
            'LilycoveCity_LilycoveMuseum_2F_Text_HonorToHaveYouVisit',
            'LilycoveCity_LilycoveMuseum_2F_Text_ItsPinkPictureFrame',
            'LilycoveCity_LilycoveMuseum_2F_Text_ItsYellowPictureFrame',
            'LilycoveCity_LilycoveMuseum_2F_Text_ItsBluePictureFrame',
            'LilycoveCity_LilycoveMuseum_2F_Text_ItsRedPictureFrame',
            'LilycoveCity_LilycoveMuseum_2F_Text_ItsGreenPictureFrame',
            'LilycoveCity_LilycoveMuseum_2F_Text_ItsPaintingOfPokemon',
            'LilycoveCity_LilycoveMuseum_2F_Text_NewPaintingsSurprisedMe',
            'LilycoveCity_LilycoveMuseum_2F_Text_NewPaintingsRatherAmusing',
            'LilycoveCity_LilycoveMuseum_2F_Text_ThesePaintingsOfYourPokemon'
        }
        self.assertTrue(required.issubset(templates))

    def test_lilycove_department_store_floors_are_bilingual(self):
        templates = validate.load(demo.ROOT / 'language_learning/field_templates.json')
        required = {
            'LilycoveCity_DepartmentStore_1F_Text_WelcomeToDeptStore',
            'LilycoveCity_DepartmentStore_1F_Text_IBuyAllSortsOfThings',
            'LilycoveCity_DepartmentStore_1F_Text_MomBuyingMeFurniture',
            'LilycoveCity_DepartmentStore_1F_Text_BuyingSomethingForAzumarill',
            'LilycoveCity_DepartmentStore_1F_Text_Azumarill',
            'LilycoveCity_DepartmentStore_1F_Text_FloorNamesSign',
            'LilycoveCity_DepartmentStore_2F_Text_LearnToUseItemsProperly',
            'LilycoveCity_DepartmentStore_2F_Text_GoodGiftForHusband',
            'LilycoveCity_DepartmentStore_2F_Text_StockUpOnItems',
            'LilycoveCity_DepartmentStore_2F_Text_UnusedFloorInfo',
            'LilycoveCity_DepartmentStore_3F_Text_ItemsBestForTougheningPokemon',
            'LilycoveCity_DepartmentStore_3F_Text_WantMoreEndurance',
            'LilycoveCity_DepartmentStore_3F_Text_GaveCarbosToSpeedUpMon',
            'LilycoveCity_DepartmentStore_3F_Text_UnusedFloorInfo',
            'LilycoveCity_DepartmentStore_4F_Text_AttackOrDefenseTM',
            'LilycoveCity_DepartmentStore_4F_Text_FiftyDifferentTMs',
            'LilycoveCity_DepartmentStore_4F_Text_PokemonOnlyHaveFourMoves',
            'LilycoveCity_DepartmentStore_4F_Text_UnusedFloorInfo',
            'LilycoveCity_DepartmentStore_5F_Text_PlaceFullOfCuteDolls',
            'LilycoveCity_DepartmentStore_5F_Text_GettingDollInsteadOfPokemon',
            'LilycoveCity_DepartmentStore_5F_Text_SellManyCuteMatsHere',
            'LilycoveCity_DepartmentStore_5F_Text_UnusedFloorInfo',
            'LilycoveCity_DepartmentStoreRooftop_Text_SetDatesForClearOutSales',
            'LilycoveCity_DepartmentStoreRooftop_Text_BeenWaitingForClearOutSale',
            'LilycoveCity_DepartmentStoreRooftop_Text_BoneDryThirsty',
            'LilycoveCity_DepartmentStoreRooftop_Text_WhichDrinkWouldYouLike',
            'LilycoveCity_DepartmentStoreRooftop_Text_CanOfDrinkDroppedDown',
            'LilycoveCity_DepartmentStoreRooftop_Text_ExtraCanOfDrinkDroppedDown',
            'LilycoveCity_DepartmentStoreRooftop_Text_NotEnoughMoney',
            'LilycoveCity_DepartmentStoreRooftop_Text_DecidedAgainstBuyingDrink'
        }
        self.assertTrue(required.issubset(templates))

    def test_lilycove_department_store_lottery_is_bilingual(self):
        templates = validate.load(demo.ROOT / 'language_learning/field_templates.json')
        required = {
            'LilycoveCity_DepartmentStore_1F_Text_LotteryCornerDrawTicket',
            'LilycoveCity_DepartmentStore_1F_Text_ComeBackTomorrow',
            'LilycoveCity_DepartmentStore_1F_Text_PleaseVisitAgain',
            'UnknownString_81C4C9F',
            'LilycoveCity_DepartmentStore_1F_Text_PleasePickTicket',
            'LilycoveCity_DepartmentStore_1F_Text_TicketNumberIsXPleaseWait',
            'LilycoveCity_DepartmentStore_1F_Text_TicketMatchesPartyMon',
            'LilycoveCity_DepartmentStore_1F_Text_TicketMatchesPCMon',
            'LilycoveCity_DepartmentStore_1F_Text_NoNumbersMatched',
            'LilycoveCity_DepartmentStore_1F_Text_TwoDigitsMatched',
            'LilycoveCity_DepartmentStore_1F_Text_ThreeDigitsMatched',
            'LilycoveCity_DepartmentStore_1F_Text_FourDigitsMatched',
            'LilycoveCity_DepartmentStore_1F_Text_AllFiveDigitsMatched',
            'LilycoveCity_DepartmentStore_1F_Text_NoRoomForThis',
            'LilycoveCity_DepartmentStore_1F_Text_PrizeWeveBeenHolding',
            'LilycoveCity_DepartmentStore_1F_Text_PleaseVisitAgain2'
        }
        self.assertTrue(required.issubset(templates))

    def test_lilycove_rival_and_outdoor_npcs_are_bilingual(self):
        templates = validate.load(demo.ROOT / 'language_learning/field_templates.json')
        required = {
            'LilycoveCity_Text_MayShoppingLetsBattle',
            'LilycoveCity_Text_MayNotRaisingPokemon',
            'LilycoveCity_Text_MayBattleMe',
            'LilycoveCity_Text_MayWontBeBeaten',
            'LilycoveCity_Text_MayDefeat',
            'LilycoveCity_Text_MayGoingBackToLittleroot',
            'LilycoveCity_Text_MayYouGoingToCollectBadges',
            'LilycoveCity_Text_MayYouGoingToPokemonLeague',
            'LilycoveCity_Text_MayYouGoingToBattleTower',
            'LilycoveCity_Text_BrendanShoppingLetsBattle',
            'LilycoveCity_Text_BrendanNoConfidence',
            'LilycoveCity_Text_BrendanBattleMe',
            'LilycoveCity_Text_BrendanWontBeBeaten',
            'LilycoveCity_Text_BrendanDefeat',
            'LilycoveCity_Text_BrendanGoingBackToLittleroot',
            'LilycoveCity_Text_BrendanYouGoingToCollectBadges',
            'LilycoveCity_Text_BrendanYouGoingToPokemonLeague',
            'LilycoveCity_Text_BrendanYouGoingToBattleTower',
            'LilycoveCity_Text_MovedLootIntoHideoutToday',
            'LilycoveCity_Text_ChanceToDoBigThings',
            'LilycoveCity_Text_DontGoNearCaveInCove',
            'LilycoveCity_Text_IfWorldBecomesOurs',
            'LilycoveCity_Text_WailmerLeapOutOfWater',
            'LilycoveCity_Text_GetLostMessingUpTraining',
            'LilycoveCity_Text_ContestHallInTown',
            'LilycoveCity_Text_StrangeCaveInCove',
            'LilycoveCity_Text_GoingToMoveDeleterForHMs',
            'LilycoveCity_Text_ImFromKanto',
            'LilycoveCity_Text_EvilTeamBeenTrainingWailmer',
            'LilycoveCity_Text_SomeonePuntedEvilTeamOut',
            'LilycoveCity_Text_SomeoneStoleMyPokemon'
        }
        self.assertTrue(required.issubset(templates))

    def test_lilycove_remaining_outdoor_dialogue_and_signs_are_bilingual(self):
        templates = validate.load(demo.ROOT / 'language_learning/field_templates.json')
        required = {
            'LilycoveCity_Text_MissingPokemonCameBack',
            'LilycoveCity_Text_ImArtDealer',
            'LilycoveCity_Text_SeaRemainsForeverYoung',
            'LilycoveCity_Text_SixtyYearsAgoHusbandProposed',
            'LilycoveCity_Text_EvilTeamRenovatedCavern',
            'LilycoveCity_Text_EvilTeamLotGoneForGood',
            'LilycoveCity_Text_CitySign',
            'LilycoveCity_Text_ContestHallSign',
            'LilycoveCity_Text_MotelSign',
            'LilycoveCity_Text_MuseumSign',
            'LilycoveCity_Text_MuseumSignPlayersExhibit',
            'LilycoveCity_Text_HarborSignUnderConstruction',
            'LilycoveCity_Text_HarborSign',
            'LilycoveCity_Text_TrainerFanClubSign',
            'LilycoveCity_Text_DepartmentStoreSign',
            'LilycoveCity_Text_MoveDeletersHouseSign'
        }
        self.assertTrue(required.issubset(templates))

    def test_lilycove_center_harbor_and_motel_are_bilingual(self):
        templates = validate.load(demo.ROOT / 'language_learning/field_templates.json')
        required = {
            'LilycoveCity_PokemonCenter_1F_Text_HowManyKindsOfPokemon',
            'LilycoveCity_PokemonCenter_1F_Text_HeardAboutRottenScoundrels',
            'LilycoveCity_PokemonCenter_1F_Text_HaventSeenRottenScoundrels',
            'UnknownString_818A10A',
            'UnknownString_818A168',
            'LilycoveCity_Harbor_Text_FerryUnavailable',
            'LilycoveCity_Harbor_Text_MayISeeYourTicket',
            'LilycoveCity_Harbor_Text_NoTicket',
            'LilycoveCity_Harbor_Text_FlashTicketWhereTo',
            'LilycoveCity_Harbor_Text_SailAnotherTime',
            'LilycoveCity_Harbor_Text_SlateportItIs',
            'LilycoveCity_Harbor_Text_BattleTowerItIs',
            'LilycoveCity_Harbor_Text_PleaseBoard',
            'LilycoveCity_Harbor_Text_WhereWouldYouLikeToGo',
            'LilycoveCity_Harbor_Text_SailorFerryUnavailable',
            'LilycoveCity_Harbor_Text_SailorFerryAvailable',
            'LilycoveCity_CoveLilyMotel_1F_Text_GuestsDoubledByMascot',
            'LilycoveCity_CoveLilyMotel_1F_Text_NoGuestsWithEvilTeam',
            'LilycoveCity_CoveLilyMotel_1F_Text_CantSeeTheTV',
            'LilycoveCity_CoveLilyMotel_1F_Text_MonFoundLostItem',
            'LilycoveCity_CoveLilyMotel_1F_Text_HeardEvilTeamHideoutBusted',
            'LilycoveCity_CoveLilyMotel_1F_Text_HouseSittingMonCaughtBurglar',
            'LilycoveCity_CoveLilyMotel_1F_Text_BetterGetWorkingOnGuestsDinner',
            'LilycoveCity_CoveLilyMotel_2F_Text_ShowMeCompletedDex',
            'LilycoveCity_CoveLilyMotel_2F_Text_FilledPokedexGiveYouThis',
            'LilycoveCity_CoveLilyMotel_2F_Text_ImTheProgrammer',
            'LilycoveCity_CoveLilyMotel_2F_Text_ImTheGraphicArtist',
            'LilycoveCity_CoveLilyMotel_2F_Text_GirlsAreCute',
            'LilycoveCity_CoveLilyMotel_2F_Text_SeaBreezeTicklesHeart',
            'LilycoveCity_CoveLilyMotel_2F_Text_NeverLeaveWithoutGameBoy'
        }
        self.assertTrue(required.issubset(templates))

    def test_lilycove_houses_and_move_deleter_are_bilingual(self):
        templates = validate.load(demo.ROOT / 'language_learning/field_templates.json')
        required = {
            'LilycoveCity_House1_Text_PokemonPartnersNotTools',
            'LilycoveCity_House1_Text_Kecleon',
            'LilycoveCity_House2_Text_NotAwakeYetHaveThis',
            'LilycoveCity_House2_Text_SleepIsEssential',
            'LilycoveCity_House3_Text_LearnFromMasterOfPokeblocks',
            'LilycoveCity_House3_Text_OhAreYouSure',
            'LilycoveCity_House3_Text_ExplainPokeblocks',
            'LilycoveCity_House3_Text_HappyToHaveQuadruplets',
            'LilycoveCity_House3_Text_GoingToWinMultiBattles',
            'LilycoveCity_House3_Text_LikeMixingAtRecordCorner',
            'LilycoveCity_House3_Text_MakePokeblocksWithBerryBlender',
            'LilycoveCity_House3_Text_GoingToEnterContest',
            'LilycoveCity_House4_Text_MysteriesAtBottomOfSea',
            'LilycoveCity_House4_Text_UnderwaterTrenchMossdeepSootopolis',
            'LilycoveCity_MoveDeletersHouse_Text_ICanMakeMonForgetMove',
            'LilycoveCity_MoveDeletersHouse_Text_WhichMonShouldForget',
            'LilycoveCity_MoveDeletersHouse_Text_WhichMoveShouldBeForgotten',
            'LilycoveCity_MoveDeletersHouse_Text_MonOnlyKnowsOneMove',
            'LilycoveCity_MoveDeletersHouse_Text_MonsMoveShouldBeForgotten',
            'LilycoveCity_MoveDeletersHouse_Text_MonHasForgottenMove',
            'LilycoveCity_MoveDeletersHouse_Text_ComeAgain',
            'LilycoveCity_MoveDeletersHouse_Text_EggCantForgetMoves'
        }
        self.assertTrue(required.issubset(templates))

    def test_lilycove_trainer_fan_club_is_bilingual(self):
        templates = validate.load(demo.ROOT / 'language_learning/field_templates.json')
        required = {
            'LilycoveCity_PokemonTrainerFanClub_Text_OhWowItsPlayer',
            'LilycoveCity_PokemonTrainerFanClub_Text_HeardAboutYouImYourFan',
            'LilycoveCity_PokemonTrainerFanClub_Text_YoureOneWeWantToWin',
            'LilycoveCity_PokemonTrainerFanClub_Text_OthersDontKnowYoureTheBest',
            'LilycoveCity_PokemonTrainerFanClub_Text_TrainersPowerIsOutOfTheOrdinary',
            'LilycoveCity_PokemonTrainerFanClub_Text_TrainerIsBestNoOneWantsToListen',
            'LilycoveCity_PokemonTrainerFanClub_Text_HearingAboutToughNewTrainer',
            'LilycoveCity_PokemonTrainerFanClub_Text_ImPullingForYou',
            'LilycoveCity_PokemonTrainerFanClub_Text_BrawlyNoImYourFan',
            'LilycoveCity_PokemonTrainerFanClub_Text_ICantHelpLikingBrawly',
            'LilycoveCity_PokemonTrainerFanClub_Text_NobodyUnderstandsBrawly',
            'LilycoveCity_PokemonTrainerFanClub_Text_MyFavoriteTrainerIsBrawly',
            'LilycoveCity_PokemonTrainerFanClub_Text_YouveSurpassedYourFather',
            'LilycoveCity_PokemonTrainerFanClub_Text_YourFatherNeverGaveUpSoKeepOnBattling',
            'LilycoveCity_PokemonTrainerFanClub_Text_LongWayToGoComparedToNorman',
            'LilycoveCity_PokemonTrainerFanClub_Text_YouAndNormanAreDifferent',
            'LilycoveCity_PokemonTrainerFanClub_Text_WeDiscussStrongestTrainers',
            'LilycoveCity_PokemonTrainerFanClub_Text_OhWoweeItsPlayer',
            'LilycoveCity_PokemonTrainerFanClub_Text_AlwaysCheerForYou',
            'LilycoveCity_PokemonTrainerFanClub_Text_EveryoneThinksTrainerIsCool',
            'LilycoveCity_PokemonTrainerFanClub_Text_TrainerIsReallyCoolItsJustMe',
            'LilycoveCity_PokemonTrainerFanClub_Text_WishThereWasTrainerLikeThat',
            'LilycoveCity_PokemonTrainerFanClub_Text_WantToBeStrongLikeYou',
            'LilycoveCity_PokemonTrainerFanClub_Text_OnlyOneWhoCheersForYou',
            'LilycoveCity_PokemonTrainerFanClub_Text_TrainerIsWickedlyCool',
            'LilycoveCity_PokemonTrainerFanClub_Text_NeverGoingToStopBeingTrainersFan',
            'LilycoveCity_PokemonTrainerFanClub_Text_YoureAmazingAfterAll',
            'LilycoveCity_PokemonTrainerFanClub_Text_ImInYourCorner',
            'LilycoveCity_PokemonTrainerFanClub_Text_ThinkTrainerIsNumberOne',
            'LilycoveCity_PokemonTrainerFanClub_Text_YoureMaybeStrongerThanTrainer',
            'LilycoveCity_PokemonTrainerFanClub_Text_YouChangedMyMind',
            'LilycoveCity_PokemonTrainerFanClub_Text_YouBattleAttractivelyInToughSituation',
            'LilycoveCity_PokemonTrainerFanClub_Text_TrainerIsStandout',
            'LilycoveCity_PokemonTrainerFanClub_Text_NoOneCanKnockYouButTrainerStronger',
            'LilycoveCity_PokemonTrainerFanClub_Text_YouImpressive',
            'LilycoveCity_PokemonTrainerFanClub_Text_OnlyIRecognizeYourTrueWorth',
            'LilycoveCity_PokemonTrainerFanClub_Text_HaventRealizedPotential',
            'LilycoveCity_PokemonTrainerFanClub_Text_YourePowerfulButNotTrueStrength'
        }
        self.assertTrue(required.issubset(templates))

    def test_lilycove_contest_hall_is_fully_bilingual(self):
        templates = validate.load(demo.ROOT / 'language_learning/field_templates.json')
        source = (demo.ROOT / 'data/maps/LilycoveCity_ContestHall/text.inc').read_text()
        symbols = set(re.findall(r'^([A-Za-z_]\w*)::', source, re.MULTILINE))
        self.assertEqual(37, len(symbols))
        self.assertTrue(symbols.issubset(templates))

    def test_route_121_is_fully_bilingual(self):
        templates = validate.load(demo.ROOT / 'language_learning/field_templates.json')
        source = (demo.ROOT / 'data/maps/Route121/text.inc').read_text(errors='replace')
        symbols = set(re.findall(r'^([A-Za-z_]\w*)::', source, re.MULTILINE))
        self.assertEqual(4, len(symbols))
        self.assertTrue(symbols.issubset(templates))

    def test_mt_pyre_first_two_floors_are_bilingual(self):
        templates = validate.load(demo.ROOT / 'language_learning/field_templates.json')
        symbols = set()
        for floor in ('MtPyre_1F', 'MtPyre_2F'):
            source = (demo.ROOT / f'data/maps/{floor}/text.inc').read_text(errors='replace')
            symbols.update(re.findall(r'^([A-Za-z_]\w*)::', source, re.MULTILINE))
        self.assertEqual(17, len(symbols))
        self.assertTrue(symbols.issubset(templates))

    def test_mt_pyre_upper_floors_are_bilingual(self):
        templates = validate.load(demo.ROOT / 'language_learning/field_templates.json')
        symbols = set()
        for floor in ('MtPyre_3F', 'MtPyre_4F', 'MtPyre_5F', 'MtPyre_6F'):
            source = (demo.ROOT / f'data/maps/{floor}/text.inc').read_text(errors='replace')
            symbols.update(re.findall(r'^([A-Za-z_]\w*)::', source, re.MULTILINE))
        self.assertEqual(18, len(symbols))
        self.assertTrue(symbols.issubset(templates))

    def test_aqua_hideout_is_bilingual(self):
        templates = validate.load(demo.ROOT / 'language_learning/field_templates.json')
        symbols = set()
        for floor in ('AquaHideout_1F', 'AquaHideout_B1F', 'AquaHideout_B2F'):
            source = (demo.ROOT / f'data/maps/{floor}/text.inc').read_text(errors='replace')
            symbols.update(re.findall(r'^([A-Za-z_]\w*)::', source, re.MULTILINE))
        self.assertEqual(26, len(symbols))
        self.assertTrue(symbols.issubset(templates))

    def test_route_124_is_bilingual(self):
        templates = validate.load(demo.ROOT / 'language_learning/field_templates.json')
        symbols = set()
        for area in ('Route124', 'Route124_DivingTreasureHuntersHouse'):
            source = (demo.ROOT / f'data/maps/{area}/text.inc').read_text(errors='replace')
            symbols.update(re.findall(r'^([A-Za-z_]\w*)::', source, re.MULTILINE))
        self.assertEqual(12, len(symbols))
        self.assertTrue(symbols.issubset(templates))

    def test_mossdeep_city_exterior_is_bilingual(self):
        templates = validate.load(demo.ROOT / 'language_learning/field_templates.json')
        source = (demo.ROOT / 'data/maps/MossdeepCity/text.inc').read_text(errors='replace')
        symbols = set(re.findall(r'^([A-Za-z_]\w*)::', source, re.MULTILINE))
        self.assertEqual(15, len(symbols))
        self.assertTrue(symbols.issubset(templates))

    def test_mossdeep_city_houses_are_bilingual(self):
        templates = validate.load(demo.ROOT / 'language_learning/field_templates.json')
        symbols = set()
        for house in ('House1', 'House2', 'House3', 'House4'):
            source = (demo.ROOT / f'data/maps/MossdeepCity_{house}/text.inc').read_text(errors='replace')
            symbols.update(re.findall(r'^([A-Za-z_]\w*)::', source, re.MULTILINE))
        self.assertEqual(17, len(symbols))
        self.assertTrue(symbols.issubset(templates))

    def test_mossdeep_city_services_are_bilingual(self):
        templates = validate.load(demo.ROOT / 'language_learning/field_templates.json')
        symbols = set()
        areas = ('MossdeepCity_Mart', 'MossdeepCity_PokemonCenter_1F',
                 'MossdeepCity_PokemonCenter_2F', 'MossdeepCity_SpaceCenter_1F',
                 'MossdeepCity_SpaceCenter_2F')
        for area in areas:
            source = (demo.ROOT / f'data/maps/{area}/text.inc').read_text(errors='replace')
            symbols.update(re.findall(r'^([A-Za-z_]\w*)::', source, re.MULTILINE))
        self.assertEqual(16, len(symbols))
        self.assertTrue(symbols.issubset(templates))

    def test_stevens_house_is_bilingual(self):
        templates = validate.load(demo.ROOT / 'language_learning/field_templates.json')
        source = (demo.ROOT / 'data/maps/MossdeepCity_StevensHouse/text.inc').read_text(errors='replace')
        symbols = set(re.findall(r'^([A-Za-z_]\w*)::', source, re.MULTILINE))
        self.assertEqual(10, len(symbols))
        self.assertTrue(symbols.issubset(templates))

    def test_mossdeep_game_corner_is_bilingual(self):
        templates = validate.load(demo.ROOT / 'language_learning/field_templates.json')
        source = (demo.ROOT / 'data/maps/MossdeepCity_GameCorner_1F/text.inc').read_text(errors='replace')
        symbols = set(re.findall(r'^([A-Za-z_]\w*)::', source, re.MULTILINE))
        self.assertEqual(11, len(symbols))
        self.assertTrue(symbols.issubset(templates))

    def test_mossdeep_gym_is_bilingual(self):
        templates = validate.load(demo.ROOT / 'language_learning/field_templates.json')
        source = (demo.ROOT / 'data/maps/MossdeepCity_Gym/text.inc').read_text(errors='replace')
        symbols = set(re.findall(r'^([A-Za-z_]\w*)::', source, re.MULTILINE))
        self.assertEqual(29, len(symbols))
        self.assertTrue(symbols.issubset(templates))

    def test_eastern_sea_story_is_bilingual(self):
        templates = validate.load(demo.ROOT / 'language_learning/field_templates.json')
        symbols = set()
        areas = ('ShoalCave_LowTideLowerRoom', 'Route128', 'SeafloorCavern_Room1',
                 'SeafloorCavern_Room3', 'SeafloorCavern_Room4')
        for area in areas:
            source = (demo.ROOT / f'data/maps/{area}/text.inc').read_text(errors='replace')
            symbols.update(re.findall(r'^([A-Za-z_]\w*)::', source, re.MULTILINE))
        self.assertEqual(23, len(symbols))
        self.assertTrue(symbols.issubset(templates))

    def test_story_team_tokens_compile(self):
        text = '{GOOD_LEADER} {EVIL_LEADER} {GOOD_TEAM} {EVIL_TEAM}'
        widths = {'GOOD_LEADER': 32, 'EVIL_LEADER': 32, 'GOOD_TEAM': 24, 'EVIL_TEAM': 24}
        data = field_templates.compile_text(text, self.latin, {}, 3, widths)
        self.assertIn(11, data)
        self.assertIn(10, data)
        self.assertIn(9, data)
        self.assertIn(8, data)

    def test_sootopolis_houses_one_through_seven_are_bilingual(self):
        templates = validate.load(demo.ROOT / 'language_learning/field_templates.json')
        symbols = set()
        for house in range(1, 8):
            source = (demo.ROOT / f'data/maps/SootopolisCity_House{house}/text.inc').read_text(errors='replace')
            symbols.update(re.findall(r'^([A-Za-z_]\w*)::', source, re.MULTILINE))
        self.assertEqual(22, len(symbols))
        self.assertTrue(symbols.issubset(templates))

    def test_sootopolis_size_house_and_services_are_bilingual(self):
        templates = validate.load(demo.ROOT / 'language_learning/field_templates.json')
        symbols = set()
        for area in ('SootopolisCity_House8', 'SootopolisCity_Mart',
                     'SootopolisCity_PokemonCenter_1F'):
            source = (demo.ROOT / f'data/maps/{area}/text.inc').read_text(errors='replace')
            symbols.update(re.findall(r'^([A-Za-z_]\w*)::', source, re.MULTILINE))
        self.assertEqual(22, len(symbols))
        self.assertTrue(symbols.issubset(templates))

    def test_sootopolis_exterior_is_bilingual(self):
        templates = validate.load(demo.ROOT / 'language_learning/field_templates.json')
        source = (demo.ROOT / 'data/maps/SootopolisCity/text.inc').read_text(errors='replace')
        symbols = set(re.findall(r'^([A-Za-z_]\w*)::', source, re.MULTILINE))
        self.assertEqual(33, len(symbols))
        self.assertTrue(symbols.issubset(templates))

    def test_sootopolis_gym_is_bilingual(self):
        templates = validate.load(demo.ROOT / 'language_learning/field_templates.json')
        source = (demo.ROOT / 'data/maps/SootopolisCity_Gym_1F/text.inc').read_text(errors='replace')
        symbols = set(re.findall(r'^([A-Za-z_]\w*)::', source, re.MULTILINE))
        self.assertEqual(35, len(symbols))
        self.assertTrue(symbols.issubset(templates))

    def test_ever_grande_approach_and_victory_road_first_floor_are_bilingual(self):
        templates = validate.load(demo.ROOT / 'language_learning/field_templates.json')
        symbols = set()
        areas = ('EverGrandeCity', 'EverGrandeCity_PokemonCenter_1F',
                 'EverGrandeCity_PokemonLeague', 'VictoryRoad_1F')
        for area in areas:
            source = (demo.ROOT / f'data/maps/{area}/text.inc').read_text(errors='replace')
            symbols.update(re.findall(r'^([A-Za-z_]\w*)::', source, re.MULTILINE))
        self.assertEqual(23, len(symbols))
        self.assertTrue(symbols.issubset(templates))

    def test_victory_road_lower_floors_are_bilingual(self):
        templates = validate.load(demo.ROOT / 'language_learning/field_templates.json')
        symbols = set()
        for floor in ('VictoryRoad_B1F', 'VictoryRoad_B2F'):
            source = (demo.ROOT / f'data/maps/{floor}/text.inc').read_text(errors='replace')
            symbols.update(re.findall(r'^([A-Za-z_]\w*)::', source, re.MULTILINE))
        self.assertEqual(21, len(symbols))
        self.assertTrue(symbols.issubset(templates))

    def test_elite_four_champion_and_hall_of_fame_are_bilingual(self):
        templates = validate.load(demo.ROOT / 'language_learning/field_templates.json')
        symbols = set()
        areas = ('EverGrandeCity_SidneysRoom', 'EverGrandeCity_PhoebesRoom',
                 'EverGrandeCity_GlaciasRoom', 'EverGrandeCity_DrakesRoom',
                 'EverGrandeCity_ChampionsRoom', 'EverGrandeCity_HallOfFame')
        for area in areas:
            source = (demo.ROOT / f'data/maps/{area}/text.inc').read_text(errors='replace')
            symbols.update(re.findall(r'^([A-Za-z_]\w*)::', source, re.MULTILINE))
        self.assertEqual(27, len(symbols))
        self.assertTrue(symbols.issubset(templates))

    def test_battle_tower_is_bilingual(self):
        templates = validate.load(demo.ROOT / 'language_learning/field_templates.json')
        symbols = set()
        for area in ('BattleTower_Outside', 'BattleTower_Lobby',
                     'BattleTower_BattleRoom'):
            source = (demo.ROOT / f'data/maps/{area}/text.inc').read_text(errors='replace')
            symbols.update(re.findall(r'^([A-Za-z_]\w*)::', source, re.MULTILINE))
        self.assertEqual(50, len(symbols))
        self.assertTrue(symbols.issubset(templates))

    def test_ss_tidal_is_bilingual(self):
        templates = validate.load(demo.ROOT / 'language_learning/field_templates.json')
        symbols = set()
        for area in ('SSTidalRooms', 'SSTidalCorridor', 'SSTidalLowerDeck'):
            source = (demo.ROOT / f'data/maps/{area}/text.inc').read_text(errors='replace')
            symbols.update(re.findall(r'^([A-Za-z_]\w*)::', source, re.MULTILINE))
        self.assertEqual(49, len(symbols))
        self.assertTrue(symbols.issubset(templates))

    def test_pacifidlog_town_is_bilingual(self):
        templates = validate.load(demo.ROOT / 'language_learning/field_templates.json')
        symbols = set()
        areas = ('PacifidlogTown', 'PacifidlogTown_House1', 'PacifidlogTown_House2',
                 'PacifidlogTown_House3', 'PacifidlogTown_House4',
                 'PacifidlogTown_House5', 'PacifidlogTown_PokemonCenter_1F')
        for area in areas:
            source = (demo.ROOT / f'data/maps/{area}/text.inc').read_text(errors='replace')
            symbols.update(re.findall(r'^([A-Za-z_]\w*)::', source, re.MULTILINE))
        self.assertEqual(34, len(symbols))
        self.assertTrue(symbols.issubset(templates))

    def test_rustboro_city_exterior_is_bilingual(self):
        templates = validate.load(demo.ROOT / 'language_learning/field_templates.json')
        source = (demo.ROOT / 'data/maps/RustboroCity/text.inc').read_text(errors='replace')
        symbols = set(re.findall(r'^([A-Za-z_]\w*)::?', source, re.MULTILINE))
        self.assertEqual(31, len(symbols))
        self.assertTrue(symbols.issubset(templates))

    def test_rustboro_gym_and_school_are_bilingual(self):
        templates = validate.load(demo.ROOT / 'language_learning/field_templates.json')
        symbols = set()
        for area in ('RustboroCity_Gym', 'RustboroCity_PokemonSchool'):
            source = (demo.ROOT / f'data/maps/{area}/text.inc').read_text(errors='replace')
            symbols.update(re.findall(r'^([A-Za-z_]\w*)::', source, re.MULTILINE))
        self.assertEqual(31, len(symbols))
        self.assertTrue(symbols.issubset(templates))

    def test_rustboro_devon_corporation_is_bilingual(self):
        templates = validate.load(demo.ROOT / 'language_learning/field_templates.json')
        symbols = set()
        for floor in ('RustboroCity_DevonCorp_1F', 'RustboroCity_DevonCorp_2F',
                      'RustboroCity_DevonCorp_3F'):
            source = (demo.ROOT / f'data/maps/{floor}/text.inc').read_text(errors='replace')
            symbols.update(re.findall(r'^([A-Za-z_]\w*)::', source, re.MULTILINE))
        self.assertEqual(36, len(symbols))
        self.assertTrue(symbols.issubset(templates))

    def test_rustboro_houses_and_services_are_bilingual(self):
        templates = validate.load(demo.ROOT / 'language_learning/field_templates.json')
        symbols = set()
        areas = ('RustboroCity_House1', 'RustboroCity_House2', 'RustboroCity_House3',
                 'RustboroCity_Flat1_1F', 'RustboroCity_Flat1_2F',
                 'RustboroCity_Flat2_1F', 'RustboroCity_Flat2_2F',
                 'RustboroCity_Flat2_3F', 'RustboroCity_CuttersHouse',
                 'RustboroCity_Mart', 'RustboroCity_PokemonCenter_1F')
        for area in areas:
            source = (demo.ROOT / f'data/maps/{area}/text.inc').read_text(errors='replace')
            symbols.update(re.findall(r'^([A-Za-z_]\w*)::', source, re.MULTILINE))
        self.assertEqual(30, len(symbols))
        self.assertTrue(symbols.issubset(templates))

    def test_slateport_harbor_and_shipyard_are_bilingual(self):
        templates = validate.load(demo.ROOT / 'language_learning/field_templates.json')
        symbols = set()
        for area in ('SlateportCity_Harbor', 'SlateportCity_SternsShipyard_1F',
                     'SlateportCity_SternsShipyard_2F'):
            source = (demo.ROOT / f'data/maps/{area}/text.inc').read_text(errors='replace')
            symbols.update(re.findall(r'^([A-Za-z_]\w*)::', source, re.MULTILINE))
        self.assertEqual(38, len(symbols))
        self.assertTrue(symbols.issubset(templates))

    def test_slateport_oceanic_museum_is_bilingual(self):
        templates = validate.load(demo.ROOT / 'language_learning/field_templates.json')
        symbols = set()
        for floor in ('SlateportCity_OceanicMuseum_1F',
                      'SlateportCity_OceanicMuseum_2F'):
            source = (demo.ROOT / f'data/maps/{floor}/text.inc').read_text(errors='replace')
            symbols.update(re.findall(r'^([A-Za-z_]\w*)::', source, re.MULTILINE))
        self.assertEqual(55, len(symbols))
        self.assertTrue(symbols.issubset(templates))

    def test_slateport_city_exterior_is_bilingual(self):
        templates = validate.load(demo.ROOT / 'language_learning/field_templates.json')
        source = (demo.ROOT / 'data/maps/SlateportCity/text.inc').read_text(errors='replace')
        symbols = set(re.findall(r'^([A-Za-z_]\w*)::', source, re.MULTILINE))
        self.assertEqual(61, len(symbols))
        self.assertTrue(symbols.issubset(templates))

    def test_slateport_houses_fan_club_and_services_are_bilingual(self):
        templates = validate.load(demo.ROOT / 'language_learning/field_templates.json')
        symbols = set()
        areas = ('SlateportCity_PokemonFanClub', 'SlateportCity_House1',
                 'SlateportCity_House2', 'SlateportCity_Mart',
                 'SlateportCity_PokemonCenter_1F')
        for area in areas:
            source = (demo.ROOT / f'data/maps/{area}/text.inc').read_text(errors='replace')
            symbols.update(re.findall(r'^([A-Za-z_]\w*)::', source, re.MULTILINE))
        self.assertEqual(36, len(symbols))
        self.assertTrue(symbols.issubset(templates))

    def test_slateport_contest_hall_is_bilingual(self):
        templates = validate.load(demo.ROOT / 'language_learning/field_templates.json')
        symbols = set()
        for area in ('SlateportCity_ContestLobby', 'SlateportCity_ContestHall'):
            source = (demo.ROOT / f'data/maps/{area}/text.inc').read_text(errors='replace')
            symbols.update(re.findall(r'^([A-Za-z_]\w*)::', source, re.MULTILINE))
        self.assertEqual(20, len(symbols))
        self.assertTrue(symbols.issubset(templates))

    def test_route_109_and_seashore_house_are_bilingual(self):
        templates = validate.load(demo.ROOT / 'language_learning/field_templates.json')
        symbols = set()
        for area in ('Route109', 'Route109_SeashoreHouse'):
            source = (demo.ROOT / f'data/maps/{area}/text.inc').read_text(errors='replace')
            symbols.update(re.findall(r'^([A-Za-z_]\w*)::', source, re.MULTILINE))
        self.assertEqual(33, len(symbols))
        self.assertTrue(symbols.issubset(templates))

    def test_route_110_is_bilingual(self):
        templates = validate.load(demo.ROOT / 'language_learning/field_templates.json')
        source = (demo.ROOT / 'data/maps/Route110/text.inc').read_text(errors='replace')
        symbols = set(re.findall(r'^([A-Za-z_]\w*)::', source, re.MULTILINE))
        self.assertEqual(39, len(symbols))
        self.assertTrue(symbols.issubset(templates))

    def test_route_110_script_dialogue_is_fully_adaptive(self):
        source = (demo.ROOT / 'data/maps/Route110/scripts.inc').read_text(errors='replace')
        referenced = set(re.findall(r'Route110_Text_[A-Za-z0-9_]+', source))
        adaptive = {
            entry['base_symbol'] for entry in opening.load()['dialogues']
            if entry.get('adaptive_translation')
        }
        self.assertEqual(84, len(referenced))
        self.assertTrue(referenced.issubset(adaptive))

    def test_trick_house_shared_rooms_are_bilingual(self):
        templates = validate.load(demo.ROOT / 'language_learning/field_templates.json')
        symbols = set()
        for area in ('Route110_TrickHouseEntrance', 'Route110_TrickHouseEnd'):
            source = (demo.ROOT / f'data/maps/{area}/text.inc').read_text(errors='replace')
            symbols.update(re.findall(r'^([A-Za-z_]\w*)::', source, re.MULTILINE))
        self.assertEqual(39, len(symbols))
        self.assertTrue(symbols.issubset(templates))

    def test_trick_house_puzzles_one_through_four_are_bilingual(self):
        templates = validate.load(demo.ROOT / 'language_learning/field_templates.json')
        symbols = set()
        for number in range(1, 5):
            source = (demo.ROOT / f'data/maps/Route110_TrickHousePuzzle{number}/text.inc').read_text(errors='replace')
            symbols.update(re.findall(r'^([A-Za-z_]\w*)::', source, re.MULTILINE))
        self.assertEqual(40, len(symbols))
        self.assertTrue(symbols.issubset(templates))

    def test_trick_house_puzzles_five_through_eight_are_bilingual(self):
        templates = validate.load(demo.ROOT / 'language_learning/field_templates.json')
        symbols = set()
        for number in range(5, 9):
            source = (demo.ROOT / f'data/maps/Route110_TrickHousePuzzle{number}/text.inc').read_text(errors='replace')
            symbols.update(re.findall(r'^([A-Za-z_]\w*)::', source, re.MULTILINE))
        self.assertEqual(58, len(symbols))
        self.assertTrue(symbols.issubset(templates))

    def test_trick_house_script_dialogue_is_fully_adaptive(self):
        sources = '\n'.join(
            path.read_text(errors='replace') for path in
            (demo.ROOT / 'data/maps').glob('Route110_TrickHouse*/scripts.inc')
        )
        referenced = set(re.findall(
            r'Route110_TrickHouse[A-Za-z0-9_]*_Text_[A-Za-z0-9_]+', sources
        ))
        adaptive = {
            entry['base_symbol'] for entry in opening.load()['dialogues']
            if entry.get('adaptive_translation')
        }
        self.assertEqual(136, len(referenced))
        self.assertTrue(referenced.issubset(adaptive))

    def test_mauville_city_exterior_is_bilingual(self):
        templates = validate.load(demo.ROOT / 'language_learning/field_templates.json')
        source = (demo.ROOT / 'data/maps/MauvilleCity/text.inc').read_text(errors='replace')
        symbols = set(re.findall(r'^([A-Za-z_]\w*)::', source, re.MULTILINE))
        self.assertEqual(28, len(symbols))
        self.assertTrue(symbols.issubset(templates))

    def test_mauville_gym_is_bilingual(self):
        templates = validate.load(demo.ROOT / 'language_learning/field_templates.json')
        source = (demo.ROOT / 'data/maps/MauvilleCity_Gym/text.inc').read_text(errors='replace')
        symbols = set(re.findall(r'^([A-Za-z_]\w*)::', source, re.MULTILINE))
        self.assertEqual(23, len(symbols))
        self.assertTrue(symbols.issubset(templates))

    def test_mauville_houses_and_services_are_bilingual(self):
        templates = validate.load(demo.ROOT / 'language_learning/field_templates.json')
        symbols = set()
        areas = ('MauvilleCity_House1', 'MauvilleCity_House2', 'MauvilleCity_Mart',
                 'MauvilleCity_PokemonCenter_1F')
        for area in areas:
            source = (demo.ROOT / f'data/maps/{area}/text.inc').read_text(errors='replace')
            symbols.update(re.findall(r'^([A-Za-z_]\w*)::', source, re.MULTILINE))
        self.assertEqual(13, len(symbols))
        self.assertTrue(symbols.issubset(templates))

    def test_mauville_bike_shop_and_game_corner_are_bilingual(self):
        templates = validate.load(demo.ROOT / 'language_learning/field_templates.json')
        symbols = set()
        for area in ('MauvilleCity_BikeShop', 'MauvilleCity_GameCorner'):
            source = (demo.ROOT / f'data/maps/{area}/text.inc').read_text(errors='replace')
            symbols.update(re.findall(r'^([A-Za-z_]\w*)::', source, re.MULTILINE))
        self.assertEqual(55, len(symbols))
        self.assertTrue(symbols.issubset(templates))

    def test_mauville_first_arrival_dialogue_is_fully_adaptive(self):
        areas = ('MauvilleCity', 'MauvilleCity_Gym', 'MauvilleCity_House1',
                 'MauvilleCity_House2', 'MauvilleCity_Mart',
                 'MauvilleCity_PokemonCenter_1F', 'MauvilleCity_BikeShop',
                 'MauvilleCity_GameCorner')
        sources = '\n'.join(
            (demo.ROOT / f'data/maps/{area}/scripts.inc').read_text(errors='replace')
            for area in areas
        )
        referenced = set(re.findall(
            r'MauvilleCity[A-Za-z0-9_]*_Text_[A-Za-z0-9_]+', sources
        ))
        adaptive = {
            entry['base_symbol'] for entry in opening.load()['dialogues']
            if entry.get('adaptive_translation')
        }
        self.assertEqual(116, len(referenced))
        self.assertTrue(referenced.issubset(adaptive))

    def test_routes_111_and_112_are_bilingual(self):
        templates = validate.load(demo.ROOT / 'language_learning/field_templates.json')
        symbols = set()
        areas = ('Route111', 'Route111_OldLadysRestStop',
                 'Route111_WinstrateFamilysHouse', 'Route112',
                 'Route112_CableCarStation')
        for area in areas:
            source = (demo.ROOT / f'data/maps/{area}/text.inc').read_text(errors='replace')
            symbols.update(re.findall(r'^([A-Za-z_]\w*)::', source, re.MULTILINE))
        self.assertEqual(45, len(symbols))
        self.assertTrue(symbols.issubset(templates))

    def test_routes_111_and_112_corridor_is_fully_adaptive(self):
        areas = ('Route111', 'Route111_OldLadysRestStop',
                 'Route111_WinstrateFamilysHouse', 'Route112',
                 'Route112_CableCarStation')
        sources = '\n'.join(
            (demo.ROOT / f'data/maps/{area}/scripts.inc').read_text(errors='replace')
            for area in areas
        )
        referenced = set(re.findall(
            r'(?:Route111|Route112)[A-Za-z0-9_]*_Text_[A-Za-z0-9_]+', sources
        ))
        adaptive = {
            entry['base_symbol'] for entry in opening.load()['dialogues']
            if entry.get('adaptive_translation')
        }
        self.assertEqual(103, len(referenced))
        self.assertTrue(referenced.issubset(adaptive))

    def test_volcanic_story_corridor_is_fully_adaptive(self):
        areas = ('MtChimney', 'MtChimney_CableCarStation',
                 'JaggedPass', 'FieryPath')
        sources = '\n'.join(
            (demo.ROOT / f'data/maps/{area}/scripts.inc').read_text(errors='replace')
            for area in areas
        )
        referenced = set(re.findall(
            r'(?:MtChimney|JaggedPass|FieryPath)[A-Za-z0-9_]*_Text_[A-Za-z0-9_]+',
            sources
        ))
        adaptive = {
            entry['base_symbol'] for entry in opening.load()['dialogues']
            if entry.get('adaptive_translation')
        }
        self.assertEqual(75, len(referenced))
        self.assertTrue(referenced.issubset(adaptive))

    def test_lavaridge_first_arrival_dialogue_is_fully_adaptive(self):
        areas = ('LavaridgeTown', 'LavaridgeTown_Gym_1F',
                 'LavaridgeTown_Gym_B1F', 'LavaridgeTown_HerbShop',
                 'LavaridgeTown_House', 'LavaridgeTown_Mart',
                 'LavaridgeTown_PokemonCenter_1F')
        sources = '\n'.join(
            (demo.ROOT / f'data/maps/{area}/scripts.inc').read_text(errors='replace')
            for area in areas
        )
        referenced = set(re.findall(
            r'LavaridgeTown[A-Za-z0-9_]*_Text_[A-Za-z0-9_]+', sources
        ))
        adaptive = {
            entry['base_symbol'] for entry in opening.load()['dialogues']
            if entry.get('adaptive_translation')
        }
        self.assertEqual(55, len(referenced))
        self.assertTrue(referenced.issubset(adaptive))

    def test_fallarbor_story_corridor_is_fully_adaptive(self):
        areas = ('Route113', 'Route113_GlassWorkshop', 'FallarborTown',
                 'FallarborTown_House1', 'FallarborTown_House2',
                 'FallarborTown_Mart', 'FallarborTown_PokemonCenter_1F',
                 'FallarborTown_ContestLobby', 'FallarborTown_ContestHall',
                 'Route114', 'Route114_FossilManiacsHouse',
                 'Route114_FossilManiacsTunnel', 'Route114_LanettesHouse',
                 'MeteorFalls_1F_1R', 'MeteorFalls_1F_2R')
        sources = '\n'.join(
            (demo.ROOT / f'data/maps/{area}/scripts.inc').read_text(errors='replace')
            for area in areas
        )
        referenced = set(re.findall(
            r'(?:Route113|FallarborTown|Route114|MeteorFalls)'
            r'[A-Za-z0-9_]*_Text_[A-Za-z0-9_]+', sources
        ))
        adaptive = {
            entry['base_symbol'] for entry in opening.load()['dialogues']
            if entry.get('adaptive_translation')
        }
        self.assertEqual(183, len(referenced))
        self.assertTrue(referenced.issubset(adaptive))

    def test_petalburg_return_is_fully_adaptive(self):
        areas = ('PetalburgCity', 'PetalburgCity_Gym',
                 'PetalburgCity_House1', 'PetalburgCity_House2',
                 'PetalburgCity_Mart', 'PetalburgCity_PokemonCenter_1F',
                 'PetalburgCity_WallysHouse')
        sources = '\n'.join(
            (demo.ROOT / f'data/maps/{area}/scripts.inc').read_text(errors='replace')
            for area in areas
        )
        referenced = set(re.findall(
            r'PetalburgCity[A-Za-z0-9_]*_Text_[A-Za-z0-9_]+', sources
        ))
        entries = opening.load()['dialogues']
        covered = {entry['base_symbol'] for entry in entries}
        bridged = {
            entry['base_symbol'] for entry in entries
            if entry.get('adaptive_translation')
        }
        self.assertEqual(98, len(referenced))
        self.assertTrue(referenced.issubset(covered))
        self.assertEqual(85, len(referenced & bridged))

    def test_routes_118_119_and_weather_story_are_fully_adaptive(self):
        areas = ('Route118', 'Route119', 'Route119_House',
                 'Route119_WeatherInstitute_1F', 'Route119_WeatherInstitute_2F')
        sources = '\n'.join(
            (demo.ROOT / f'data/maps/{area}/scripts.inc').read_text(errors='replace')
            for area in areas
        )
        referenced = set(re.findall(
            r'(?:Route118|Route119)[A-Za-z0-9_]*_Text_[A-Za-z0-9_]+', sources
        ))
        adaptive = {
            entry['base_symbol'] for entry in opening.load()['dialogues']
            if entry.get('adaptive_translation')
        }
        self.assertEqual(124, len(referenced))
        self.assertTrue(referenced.issubset(adaptive))

    def test_fortree_and_route_120_are_fully_adaptive(self):
        areas = ('FortreeCity', 'FortreeCity_DecorationShop', 'FortreeCity_Gym',
                 'FortreeCity_House1', 'FortreeCity_House2', 'FortreeCity_House3',
                 'FortreeCity_House4', 'FortreeCity_House5', 'FortreeCity_Mart',
                 'FortreeCity_PokemonCenter_1F', 'Route120')
        sources = '\n'.join(
            (demo.ROOT / f'data/maps/{area}/scripts.inc').read_text(errors='replace')
            for area in areas
        )
        referenced = set(re.findall(
            r'(?:FortreeCity|Route120)[A-Za-z0-9_]*_Text_[A-Za-z0-9_]+', sources
        ))
        adaptive = {
            entry['base_symbol'] for entry in opening.load()['dialogues']
            if entry.get('adaptive_translation')
        }
        self.assertEqual(120, len(referenced))
        self.assertTrue(referenced.issubset(adaptive))

    def test_routes_121_123_safari_and_mt_pyre_are_fully_adaptive(self):
        areas = ('Route121', 'Route121_SafariZoneEntrance', 'Route122', 'Route123',
                 'Route123_BerryMastersHouse', 'MtPyre_1F', 'MtPyre_2F',
                 'MtPyre_3F', 'MtPyre_4F', 'MtPyre_5F', 'MtPyre_6F',
                 'MtPyre_Exterior', 'MtPyre_Summit', 'SafariZone_Northeast',
                 'SafariZone_Northwest', 'SafariZone_RestHouse',
                 'SafariZone_Southeast', 'SafariZone_Southwest')
        sources = '\n'.join(
            (demo.ROOT / f'data/maps/{area}/scripts.inc').read_text(errors='replace')
            for area in areas
        )
        referenced = set(re.findall(
            r'(?:Route12[123]|MtPyre|SafariZone)[A-Za-z0-9_]*_Text_[A-Za-z0-9_]+',
            sources
        ))
        adaptive = {
            entry['base_symbol'] for entry in opening.load()['dialogues']
            if entry.get('adaptive_translation')
        }
        self.assertEqual(153, len(referenced))
        self.assertTrue(referenced.issubset(adaptive))

    def test_lilycove_and_aqua_hideout_are_fully_adaptive(self):
        areas = ('AquaHideout_1F', 'AquaHideout_B1F', 'AquaHideout_B2F',
                 'LilycoveCity', 'LilycoveCity_ContestHall',
                 'LilycoveCity_ContestLobby', 'LilycoveCity_CoveLilyMotel_1F',
                 'LilycoveCity_CoveLilyMotel_2F', 'LilycoveCity_DepartmentStore_1F',
                 'LilycoveCity_DepartmentStore_2F', 'LilycoveCity_DepartmentStore_3F',
                 'LilycoveCity_DepartmentStore_4F', 'LilycoveCity_DepartmentStore_5F',
                 'LilycoveCity_DepartmentStoreElevator',
                 'LilycoveCity_DepartmentStoreRooftop', 'LilycoveCity_Harbor',
                 'LilycoveCity_House1', 'LilycoveCity_House2', 'LilycoveCity_House3',
                 'LilycoveCity_House4', 'LilycoveCity_LilycoveMuseum_1F',
                 'LilycoveCity_LilycoveMuseum_2F', 'LilycoveCity_MoveDeletersHouse',
                 'LilycoveCity_PokemonCenter_1F', 'LilycoveCity_PokemonTrainerFanClub')
        sources = '\n'.join(
            (demo.ROOT / f'data/maps/{area}/scripts.inc').read_text(errors='replace')
            for area in areas
        )
        referenced = set(re.findall(
            r'(?:LilycoveCity|AquaHideout)[A-Za-z0-9_]*_Text_[A-Za-z0-9_]+',
            sources
        ))
        adaptive = {
            entry['base_symbol'] for entry in opening.load()['dialogues']
            if entry.get('adaptive_translation')
        }
        self.assertEqual(320, len(referenced))
        self.assertTrue(referenced.issubset(adaptive))

    def test_route_124_mossdeep_and_shoal_cave_are_fully_adaptive(self):
        areas = ('Route124', 'Route124_DivingTreasureHuntersHouse',
                 'MossdeepCity', 'MossdeepCity_GameCorner_1F',
                 'MossdeepCity_GameCorner_B1F', 'MossdeepCity_Gym',
                 'MossdeepCity_House1', 'MossdeepCity_House2',
                 'MossdeepCity_House3', 'MossdeepCity_House4',
                 'MossdeepCity_Mart', 'MossdeepCity_PokemonCenter_1F',
                 'MossdeepCity_PokemonCenter_2F', 'MossdeepCity_SpaceCenter_1F',
                 'MossdeepCity_SpaceCenter_2F', 'MossdeepCity_StevensHouse',
                 'ShoalCave_HighTideEntranceRoom', 'ShoalCave_HighTideInnerRoom',
                 'ShoalCave_LowTideEntranceRoom', 'ShoalCave_LowTideIceRoom',
                 'ShoalCave_LowTideInnerRoom', 'ShoalCave_LowTideLowerRoom',
                 'ShoalCave_LowTideStairsRoom')
        sources = '\n'.join(
            (demo.ROOT / f'data/maps/{area}/scripts.inc').read_text(errors='replace')
            for area in areas
        )
        referenced = set(re.findall(
            r'(?:Route124|MossdeepCity|ShoalCave)[A-Za-z0-9_]*_Text_[A-Za-z0-9_]+',
            sources
        ))
        adaptive = {
            entry['base_symbol'] for entry in opening.load()['dialogues']
            if entry.get('adaptive_translation')
        }
        self.assertEqual(157, len(referenced))
        self.assertTrue(referenced.issubset(adaptive))

    def test_routes_125_128_and_sapphire_seafloor_story_are_fully_adaptive(self):
        route_sources = '\n'.join(
            (demo.ROOT / f'data/maps/Route{route}/scripts.inc').read_text(errors='replace')
            for route in range(125, 129)
        )
        cavern_sources = '\n'.join(
            (demo.ROOT / f'data/maps/{area}/scripts.inc').read_text(errors='replace')
            for area in ('SeafloorCavern_Room1', 'SeafloorCavern_Room3',
                         'SeafloorCavern_Room4')
        )
        climax_source = (
            demo.ROOT / 'data/maps/SeafloorCavern_Room9/scripts.inc'
        ).read_text(errors='replace')
        underwater_source = (
            demo.ROOT / 'data/maps/Underwater_SeafloorCavern/scripts.inc'
        ).read_text(errors='replace')
        referenced = set(re.findall(
            r'Route12[5-8][A-Za-z0-9_]*_Text_[A-Za-z0-9_]+', route_sources
        ))
        referenced.update(re.findall(
            r'SeafloorCavern_Room[134][A-Za-z0-9_]*_Text_[A-Za-z0-9_]+',
            cavern_sources
        ))
        referenced.update(re.findall(r'UnknownString_81B[0-9A-F]+', climax_source))
        referenced.update(re.findall(
            r'Underwater_SeafloorCavern_Text_[A-Za-z0-9_]+', underwater_source
        ))
        adaptive = {
            entry['base_symbol'] for entry in opening.load()['dialogues']
            if entry.get('adaptive_translation')
        }
        self.assertEqual(117, len(referenced))
        self.assertTrue(referenced.issubset(adaptive))

    def test_sapphire_sootopolis_and_cave_of_origin_are_fully_adaptive(self):
        areas = ('SootopolisCity', 'SootopolisCity_Gym_1F',
                 'SootopolisCity_Gym_B1F', 'SootopolisCity_House1',
                 'SootopolisCity_House2', 'SootopolisCity_House3',
                 'SootopolisCity_House4', 'SootopolisCity_House5',
                 'SootopolisCity_House6', 'SootopolisCity_House7',
                 'SootopolisCity_House8', 'SootopolisCity_Mart',
                 'SootopolisCity_PokemonCenter_1F')
        sources = '\n'.join(
            (demo.ROOT / f'data/maps/{area}/scripts.inc').read_text(errors='replace')
            for area in areas
        )
        referenced = set(re.findall(
            r'(?:SootopolisCity[A-Za-z0-9_]*_Text_[A-Za-z0-9_]+|ClosedSootopolisDoorText)',
            sources
        ))
        ruby_only = {
            'SootopolisCity_Text_YouCameInScorchingSun',
            'SootopolisCity_Text_MyNameIsWallaceSunshine',
            'SootopolisCity_Text_ThatIsTheRedOrb',
            'SootopolisCity_Text_PeopleNeedSunlightToLive',
            'SootopolisCity_Text_CaveOfOriginWithRedOrb',
            'SootopolisCity_Text_NeverExpectedHoldingRedOrb',
            'SootopolisCity_Text_YouMustGoWithRedOrb',
            'SootopolisCity_Text_YoullBeOkayRuby',
        }
        referenced.difference_update(ruby_only)
        cave_source = (
            demo.ROOT / 'data/maps/CaveOfOrigin_B4F/scripts.inc'
        ).read_text(errors='replace')
        referenced.update(re.findall(r'UnknownString_81B4F[0-9A-F]+', cave_source))
        adaptive = {
            entry['base_symbol'] for entry in opening.load()['dialogues']
            if entry.get('adaptive_translation')
        }
        self.assertEqual(112, len(referenced))
        self.assertTrue(referenced.issubset(adaptive))
        sootopolis_text = (
            demo.ROOT / 'data/maps/SootopolisCity/text.inc'
        ).read_text(errors='replace')
        self.assertIn('ClosedSootopolisDoorText::', sootopolis_text)

    def test_routes_129_134_pacifidlog_and_sealed_chamber_are_fully_adaptive(self):
        areas = ('Route129', 'Route130', 'Route131', 'Route132', 'Route133',
                 'Route134', 'PacifidlogTown', 'PacifidlogTown_House1',
                 'PacifidlogTown_House2', 'PacifidlogTown_House3',
                 'PacifidlogTown_House4', 'PacifidlogTown_House5',
                 'PacifidlogTown_PokemonCenter_1F', 'SealedChamber_InnerRoom',
                 'SealedChamber_OuterRoom')
        sources = '\n'.join(
            (demo.ROOT / f'data/maps/{area}/scripts.inc').read_text(errors='replace')
            for area in areas
        )
        referenced = set(re.findall(
            r'(?:Route1(?:29|3[0-4])|PacifidlogTown|SealedChamber)'
            r'[A-Za-z0-9_]*_Text_[A-Za-z0-9_]+', sources
        ))
        adaptive = {
            entry['base_symbol'] for entry in opening.load()['dialogues']
            if entry.get('adaptive_translation')
        }
        self.assertEqual(116, len(referenced))
        self.assertTrue(referenced.issubset(adaptive))
        templates = validate.load(demo.ROOT / 'language_learning/field_templates.json')
        self.assertEqual('In der Wand ist\\nein großes Loch.',
                         templates['SealedChamber_OuterRoom_Text_1A13BE']['de'])
        self.assertEqual('В стене большая дыра.',
                         templates['SealedChamber_OuterRoom_Text_1A13BE']['ru'])

    def test_abandoned_ship_is_fully_adaptive(self):
        sources = '\n'.join(
            path.read_text(errors='replace')
            for path in sorted((demo.ROOT / 'data/maps').glob('AbandonedShip*/scripts.inc'))
        )
        referenced = set(re.findall(
            r'AbandonedShip[A-Za-z0-9_]*_Text_[A-Za-z0-9_]+', sources
        ))
        adaptive = {
            entry['base_symbol'] for entry in opening.load()['dialogues']
            if entry.get('adaptive_translation')
        }
        self.assertEqual(39, len(referenced))
        self.assertTrue(referenced.issubset(adaptive))

    def test_ever_grande_and_victory_road_are_fully_adaptive(self):
        areas = ('EverGrandeCity', 'EverGrandeCity_PokemonCenter_1F',
                 'EverGrandeCity_PokemonLeague', 'VictoryRoad_1F',
                 'VictoryRoad_B1F', 'VictoryRoad_B2F')
        sources = '\n'.join(
            (demo.ROOT / f'data/maps/{area}/scripts.inc').read_text(errors='replace')
            for area in areas
        )
        referenced = set(re.findall(
            r'(?:EverGrandeCity|VictoryRoad)[A-Za-z0-9_]*_Text_[A-Za-z0-9_]+',
            sources
        ))
        adaptive = {
            entry['base_symbol'] for entry in opening.load()['dialogues']
            if entry.get('adaptive_translation')
        }
        self.assertEqual(44, len(referenced))
        self.assertTrue(referenced.issubset(adaptive))

    def test_elite_four_champion_and_hall_of_fame_are_fully_adaptive(self):
        areas = ('EverGrandeCity_SidneysRoom', 'EverGrandeCity_PhoebesRoom',
                 'EverGrandeCity_GlaciasRoom', 'EverGrandeCity_DrakesRoom',
                 'EverGrandeCity_ChampionsRoom', 'EverGrandeCity_HallOfFame')
        sources = '\n'.join(
            (demo.ROOT / f'data/maps/{area}/scripts.inc').read_text(errors='replace')
            for area in areas
        )
        referenced = set(re.findall(
            r'EverGrandeCity_(?:SidneysRoom|PhoebesRoom|GlaciasRoom|DrakesRoom|ChampionsRoom|HallOfFame)_Text_[A-Za-z0-9_]+',
            sources
        ))
        adaptive = {
            entry['base_symbol'] for entry in opening.load()['dialogues']
            if entry.get('adaptive_translation')
        }
        self.assertEqual(27, len(referenced))
        self.assertTrue(referenced.issubset(adaptive))

    def test_postgame_homecoming_and_battle_tower_are_fully_adaptive(self):
        sources = '\n'.join([
            (demo.ROOT / 'data/scripts/players_house.inc').read_text(errors='replace'),
            (demo.ROOT / 'data/scripts/tv.inc').read_text(errors='replace'),
            (demo.ROOT / 'data/event_scripts.s').read_text(errors='replace'),
        ] + [
            (demo.ROOT / f'data/maps/{area}/scripts.inc').read_text(errors='replace')
            for area in ('BattleTower_Outside', 'BattleTower_Lobby',
                         'BattleTower_BattleRoom')
        ])
        tower = set(re.findall(
            r'BattleTower_(?:Outside|Lobby|BattleRoom)_Text_[A-Za-z0-9_]+',
            sources
        ))
        homecoming = {
            'PlayersHouse_1F_Text_TicketFromBrineyCameForYou',
            'PlayersHouse_1F_Text_PortsInSlateportLilycove',
            'PlayersHouse_1F_Text_BetterGetBackToGym',
            'PlayersHouse_1F_Text_DadShouldStayLonger',
            'UnknownString_8172D30', 'UnknownString_8172C50',
        }
        adaptive = {
            entry['base_symbol'] for entry in opening.load()['dialogues']
            if entry.get('adaptive_translation')
        }
        self.assertEqual(61, len(tower))
        self.assertTrue((tower | homecoming).issubset(adaptive))
        home_text = (demo.ROOT / 'data/maps/LittlerootTown_BrendansHouse_1F/text.inc').read_text(
            encoding='utf-8', errors='replace')
        self.assertIn('UnknownString_8172D30::', home_text)
        self.assertIn('UnknownString_8172C50::', home_text)

    def test_verdanturf_and_rusturf_tunnel_are_bilingual(self):
        templates = validate.load(demo.ROOT / 'language_learning/field_templates.json')
        symbols = set()
        areas = ('VerdanturfTown', 'VerdanturfTown_House',
                 'VerdanturfTown_WandasHouse',
                 'VerdanturfTown_FriendshipRatersHouse', 'VerdanturfTown_Mart',
                 'VerdanturfTown_PokemonCenter_1F', 'VerdanturfTown_ContestLobby',
                 'VerdanturfTown_ContestHall', 'RusturfTunnel')
        for area in areas:
            source = (demo.ROOT / f'data/maps/{area}/text.inc').read_text(errors='replace')
            symbols.update(re.findall(r'^([A-Za-z_]\w*)::', source, re.MULTILINE))
        self.assertEqual(62, len(symbols))
        self.assertTrue(symbols.issubset(templates))

    def test_route_113_and_fallarbor_are_bilingual(self):
        templates = validate.load(demo.ROOT / 'language_learning/field_templates.json')
        symbols = set()
        areas = ('Route113', 'Route113_GlassWorkshop', 'FallarborTown',
                 'FallarborTown_House1', 'FallarborTown_House2',
                 'FallarborTown_Mart', 'FallarborTown_PokemonCenter_1F',
                 'FallarborTown_ContestLobby', 'FallarborTown_ContestHall')
        for area in areas:
            source = (demo.ROOT / f'data/maps/{area}/text.inc').read_text(errors='replace')
            symbols.update(re.findall(r'^([A-Za-z_]\w*)::', source, re.MULTILINE))
        self.assertEqual(60, len(symbols))
        self.assertTrue(symbols.issubset(templates))

    def test_route_114_and_meteor_falls_are_bilingual(self):
        templates = validate.load(demo.ROOT / 'language_learning/field_templates.json')
        symbols = set()
        areas = ('Route114', 'Route114_FossilManiacsHouse',
                 'Route114_FossilManiacsTunnel', 'Route114_LanettesHouse',
                 'MeteorFalls_1F_1R', 'MeteorFalls_1F_2R')
        for area in areas:
            source = (demo.ROOT / f'data/maps/{area}/text.inc').read_text(errors='replace')
            symbols.update(re.findall(r'^([A-Za-z_]\w*)::', source, re.MULTILINE))
        self.assertEqual(53, len(symbols))
        self.assertTrue(symbols.issubset(templates))

    def test_mt_chimney_and_jagged_pass_are_bilingual(self):
        templates = validate.load(demo.ROOT / 'language_learning/field_templates.json')
        symbols = set()
        for area in ('MtChimney', 'MtChimney_CableCarStation', 'JaggedPass'):
            source = (demo.ROOT / f'data/maps/{area}/text.inc').read_text(errors='replace')
            symbols.update(re.findall(r'^([A-Za-z_]\w*)::', source, re.MULTILINE))
        story = (demo.ROOT / 'data/text/aqua_chimney.inc').read_text(errors='replace')
        symbols.update(re.findall(r'^([A-Za-z_]\w*)::', story, re.MULTILINE))
        self.assertEqual(68, len(symbols))
        self.assertTrue(symbols.issubset(templates))

    def test_lavaridge_town_and_gym_are_bilingual(self):
        templates = validate.load(demo.ROOT / 'language_learning/field_templates.json')
        symbols = set()
        areas = ('LavaridgeTown', 'LavaridgeTown_Gym_1F',
                 'LavaridgeTown_HerbShop', 'LavaridgeTown_House',
                 'LavaridgeTown_Mart', 'LavaridgeTown_PokemonCenter_1F')
        for area in areas:
            source = (demo.ROOT / f'data/maps/{area}/text.inc').read_text(errors='replace')
            symbols.update(re.findall(r'^([A-Za-z_]\w*)::', source, re.MULTILINE))
        self.assertEqual(55, len(symbols))
        self.assertTrue(symbols.issubset(templates))

    def test_petalburg_gym_is_bilingual(self):
        templates = validate.load(demo.ROOT / 'language_learning/field_templates.json')
        source = (demo.ROOT / 'data/maps/PetalburgCity_Gym/text.inc').read_text(errors='replace')
        symbols = set(re.findall(r'^([A-Za-z_]\w*)::', source, re.MULTILINE))
        self.assertEqual(66, len(symbols))
        self.assertTrue(symbols.issubset(templates))

    def test_petalburg_town_is_bilingual(self):
        templates = validate.load(demo.ROOT / 'language_learning/field_templates.json')
        symbols = set()
        areas = ('PetalburgCity', 'PetalburgCity_House1', 'PetalburgCity_House2',
                 'PetalburgCity_Mart', 'PetalburgCity_PokemonCenter_1F',
                 'PetalburgCity_WallysHouse')
        for area in areas:
            source = (demo.ROOT / f'data/maps/{area}/text.inc').read_text(errors='replace')
            symbols.update(re.findall(r'^([A-Za-z_]\w*)::', source, re.MULTILINE))
        self.assertEqual(31, len(symbols))
        self.assertTrue(symbols.issubset(templates))

    def test_routes_118_119_and_weather_institute_are_bilingual(self):
        templates = validate.load(demo.ROOT / 'language_learning/field_templates.json')
        symbols = set()
        areas = ('Route118', 'Route119', 'Route119_House',
                 'Route119_WeatherInstitute_1F', 'Route119_WeatherInstitute_2F')
        for area in areas:
            source = (demo.ROOT / f'data/maps/{area}/text.inc').read_text(errors='replace')
            symbols.update(re.findall(r'^([A-Za-z_]\w*)::', source, re.MULTILINE))
        self.assertEqual(52, len(symbols))
        self.assertTrue(symbols.issubset(templates))

    def test_fortree_and_route_120_are_bilingual(self):
        templates = validate.load(demo.ROOT / 'language_learning/field_templates.json')
        symbols = set()
        areas = ('FortreeCity', 'FortreeCity_DecorationShop', 'FortreeCity_Gym',
                 'FortreeCity_House1', 'FortreeCity_House2', 'FortreeCity_House3',
                 'FortreeCity_House4', 'FortreeCity_House5', 'FortreeCity_Mart',
                 'FortreeCity_PokemonCenter_1F', 'Route120')
        for area in areas:
            source = (demo.ROOT / f'data/maps/{area}/text.inc').read_text(errors='replace')
            symbols.update(re.findall(r'^([A-Za-z_]\w*)::', source, re.MULTILINE))
        self.assertEqual(79, len(symbols))
        self.assertTrue(symbols.issubset(templates))

    def test_remaining_midgame_routes_are_bilingual(self):
        templates = validate.load(demo.ROOT / 'language_learning/field_templates.json')
        symbols = set()
        areas = ('Route123', 'NewMauville_Entrance', 'NewMauville_Inside',
                 'Route115', 'Route116', 'Route116_TunnelersRestHouse', 'Route117',
                 'Route110_SeasideCyclingRoadNorthEntrance',
                 'Route110_SeasideCyclingRoadSouthEntrance')
        for area in areas:
            source = (demo.ROOT / f'data/maps/{area}/text.inc').read_text(errors='replace')
            symbols.update(re.findall(r'^([A-Za-z_]\w*)::', source, re.MULTILINE))
        self.assertEqual(47, len(symbols))
        self.assertTrue(symbols.issubset(templates))

    def test_littleroot_and_early_routes_are_bilingual(self):
        templates = validate.load(demo.ROOT / 'language_learning/field_templates.json')
        opening_entries = validate.load(demo.ROOT / 'language_learning/opening.json')['dialogues']
        covered = set(templates) | {entry['base_symbol'] for entry in opening_entries}
        symbols = set()
        areas = ('LittlerootTown', 'LittlerootTown_BrendansHouse_1F',
                 'LittlerootTown_MaysHouse_2F',
                 'LittlerootTown_ProfessorBirchsLab', 'Route102', 'Route103')
        for area in areas:
            source = (demo.ROOT / f'data/maps/{area}/text.inc').read_text(errors='replace')
            symbols.update(re.findall(r'^([A-Za-z_]\w*)::', source, re.MULTILINE))
        self.assertEqual(91, len(symbols))
        self.assertTrue(symbols.issubset(covered))

    def test_route_104_and_petalburg_woods_are_bilingual(self):
        templates = validate.load(demo.ROOT / 'language_learning/field_templates.json')
        symbols = set()
        for area in ('Route104', 'Route104_MrBrineysHouse', 'PetalburgWoods'):
            source = (demo.ROOT / f'data/maps/{area}/text.inc').read_text(errors='replace')
            symbols.update(re.findall(r'^([A-Za-z_]\w*)::', source, re.MULTILINE))
        self.assertEqual(50, len(symbols))
        self.assertTrue(symbols.issubset(templates))

    def test_dewford_and_granite_cave_are_bilingual(self):
        templates = validate.load(demo.ROOT / 'language_learning/field_templates.json')
        symbols = set()
        areas = ('DewfordTown', 'DewfordTown_Gym', 'DewfordTown_Hall',
                 'DewfordTown_House1', 'DewfordTown_House2',
                 'DewfordTown_PokemonCenter_1F', 'GraniteCave_1F',
                 'GraniteCave_StevensRoom')
        for area in areas:
            source = (demo.ROOT / f'data/maps/{area}/text.inc').read_text(errors='replace')
            symbols.update(re.findall(r'^([A-Za-z_]\w*)::', source, re.MULTILINE))
        self.assertEqual(87, len(symbols))
        self.assertTrue(symbols.issubset(templates))

    def test_abandoned_ship_and_route_106_are_bilingual(self):
        templates = validate.load(demo.ROOT / 'language_learning/field_templates.json')
        symbols = set()
        areas = ('AbandonedShip_CaptainsOffice', 'AbandonedShip_Corridors_1F',
                 'AbandonedShip_Corridors_B1F', 'AbandonedShip_HiddenFloorCorridors',
                 'AbandonedShip_HiddenFloorRooms', 'AbandonedShip_Rooms2_1F',
                 'AbandonedShip_Rooms2_B1F', 'AbandonedShip_Rooms_1F',
                 'AbandonedShip_Rooms_B1F', 'Route106')
        for area in areas:
            source = (demo.ROOT / f'data/maps/{area}/text.inc').read_text(errors='replace')
            symbols.update(re.findall(r'^([A-Za-z_]\w*)::', source, re.MULTILINE))
        self.assertEqual(40, len(symbols))
        self.assertTrue(symbols.issubset(templates))

    def test_all_production_map_text_is_bilingual(self):
        templates = validate.load(demo.ROOT / 'language_learning/field_templates.json')
        opening_entries = validate.load(demo.ROOT / 'language_learning/opening.json')['dialogues']
        covered = set(templates) | {entry['base_symbol'] for entry in opening_entries}
        symbols = set()
        maps_root = demo.ROOT / 'data/maps'
        for area in maps_root.iterdir():
            source_path = area / 'text.inc'
            if not source_path.exists() or 'Prototype' in area.name:
                continue
            source = source_path.read_text(errors='replace')
            symbols.update(re.findall(r'^([A-Za-z_]\w*)::', source, re.MULTILINE))
        self.assertGreaterEqual(len(symbols), 2362)
        self.assertEqual(set(), symbols - covered)

    def test_shared_berry_dialogue_is_bilingual(self):
        templates = validate.load(demo.ROOT / 'language_learning/field_templates.json')
        symbols = set()
        for name in ('berries.inc', 'berry_tree.inc'):
            source = (demo.ROOT / 'data/text' / name).read_text(errors='replace')
            symbols.update(re.findall(r'^([A-Za-z_]\w*)::', source, re.MULTILINE))
        self.assertEqual(60, len(symbols))
        self.assertTrue(symbols.issubset(templates))

    def test_day_care_and_safari_zone_are_bilingual(self):
        templates = validate.load(demo.ROOT / 'language_learning/field_templates.json')
        symbols = set()
        for name in ('day_care.inc', 'safari_zone.inc'):
            source = (demo.ROOT / 'data/text' / name).read_text(errors='replace')
            symbols.update(re.findall(r'^([A-Za-z_]\w*)::', source, re.MULTILINE))
        self.assertEqual(66, len(symbols))
        self.assertTrue(symbols.issubset(templates))

    def test_cable_club_dialogue_is_bilingual(self):
        templates = validate.load(demo.ROOT / 'language_learning/field_templates.json')
        source = (demo.ROOT / 'data/text/cable_club.inc').read_text(errors='replace')
        symbols = set(re.findall(r'^([A-Za-z_]\w*)(?:::|:)', source, re.MULTILINE))
        self.assertEqual(45, len(symbols))
        self.assertTrue(symbols.issubset(templates))

    def test_shared_cable_club_welcome_text_is_bilingual(self):
        templates = validate.load(demo.ROOT / 'language_learning/field_templates.json')
        source = (demo.ROOT / 'data/text/pkmn_center_nurse.inc').read_text(errors='replace')
        symbols = set(re.findall(r'^(UnknownString_[A-Za-z0-9_]+):', source, re.MULTILINE))
        self.assertEqual(3, len(symbols))
        self.assertTrue(symbols.issubset(templates))

    def test_mt_chimney_story_dialogue_is_bilingual(self):
        templates = validate.load(demo.ROOT / 'language_learning/field_templates.json')
        source = (demo.ROOT / 'data/text/magma_chimney.inc').read_text(errors='replace')
        symbols = set(re.findall(r'^([A-Za-z_]\w*)(?:::|:)', source, re.MULTILINE))
        self.assertEqual(24, len(symbols))
        self.assertTrue(symbols.issubset(templates))

    def test_mt_pyre_summit_story_dialogue_is_bilingual(self):
        templates = validate.load(demo.ROOT / 'language_learning/field_templates.json')
        source = (demo.ROOT / 'data/text/magma_summit.inc').read_text(errors='replace')
        symbols = set(re.findall(r'^([A-Za-z_]\w*)(?:::|:)', source, re.MULTILINE))
        self.assertEqual(22, len(symbols))
        self.assertTrue(symbols.issubset(templates))

    def test_sapphire_kyogre_awakening_dialogue_is_bilingual(self):
        templates = validate.load(demo.ROOT / 'language_learning/field_templates.json')
        source = (demo.ROOT / 'data/text/aqua_awakening.inc').read_text(errors='replace')
        symbols = set(re.findall(r'^([A-Za-z_]\w*)(?:::|:)', source, re.MULTILINE))
        self.assertEqual(15, len(symbols))
        self.assertTrue(symbols.issubset(templates))

    def test_sapphire_team_aqua_summit_dialogue_is_bilingual(self):
        templates = validate.load(demo.ROOT / 'language_learning/field_templates.json')
        source = (demo.ROOT / 'data/text/aqua_summit.inc').read_text(errors='replace')
        symbols = set(re.findall(r'^([A-Za-z_]\w*)(?:::|:)', source, re.MULTILINE))
        self.assertEqual(22, len(symbols))
        self.assertTrue(symbols.issubset(templates))

    def test_legendary_settlement_dialogue_is_bilingual(self):
        templates = validate.load(demo.ROOT / 'language_learning/field_templates.json')
        symbols = set()
        for name in ('aqua_settled.inc', 'magma_settled.inc'):
            source = (demo.ROOT / 'data/text' / name).read_text(errors='replace')
            symbols.update(re.findall(r'^([A-Za-z_]\w*)(?:::|:)', source, re.MULTILINE))
        self.assertEqual(8, len(symbols))
        self.assertTrue(symbols.issubset(templates))

    def test_secret_base_shared_dialogue_is_bilingual(self):
        templates = validate.load(demo.ROOT / 'language_learning/field_templates.json')
        source = (demo.ROOT / 'data/text/secret_base.inc').read_text(errors='replace')
        symbols = set(re.findall(r'^([A-Za-z_]\w*)(?:::|:)', source, re.MULTILINE))
        self.assertEqual(16, len(symbols))
        self.assertTrue(symbols.issubset(templates))

    def test_braille_and_regi_puzzle_text_is_bilingual(self):
        templates = validate.load(demo.ROOT / 'language_learning/field_templates.json')
        source = (demo.ROOT / 'data/text/braille.inc').read_text(errors='replace')
        symbols = set(re.findall(r'^([A-Za-z_]\w*)(?:::|:)', source, re.MULTILINE))
        self.assertEqual(22, len(symbols))
        self.assertTrue(symbols.issubset(templates))
        script_commands = (demo.ROOT / 'src/scrcmd.c').read_text(encoding='utf-8')
        handler = script_commands.split('bool8 ScrCmd_braillemessage', 1)[1].split('\n}', 1)[0]
        self.assertIn('translated = Learner_Translate(ptr)', handler)
        self.assertIn('StringCopy(gStringVar4, translated)', handler)

    def test_shared_furniture_surf_daycare_and_safari_text_is_bilingual(self):
        templates = validate.load(demo.ROOT / 'language_learning/field_templates.json')
        required = {
            'check_furniture.inc': {
                'Text_PictureBookshelf', 'Text_Bookshelf',
                'Text_PokemonCenterBookshelf', 'Text_Vase',
                'Text_EmptyTrashCan', 'Text_ShopShelf', 'Text_Blueprint',
            },
            'surf.inc': {'gText_WantToUseSurf', 'gText_PlayerUsedSurf'},
            'day_care.inc': {
                'UnknownString_81B2858', 'UnknownString_81B2B27',
                'UnknownString_81B2C68',
            },
            'safari_zone.inc': {
                'UnknownString_81C34B2', 'UnknownString_81C34E4',
                'UnknownString_81C3514', 'UnknownString_81C354E',
                'UnknownString_81C3583', 'UnknownString_81C35A9',
            },
        }
        all_required = set()
        for filename, symbols in required.items():
            source = (demo.ROOT / 'data/text' / filename).read_text(errors='replace')
            exported = set(re.findall(r'^([A-Za-z_]\w*)::', source, re.MULTILINE))
            self.assertTrue(symbols.issubset(exported))
            all_required.update(symbols)
        required = all_required
        self.assertTrue(required.issubset(templates))

    def test_pokedex_rating_dialogue_is_bilingual(self):
        templates = validate.load(demo.ROOT / 'language_learning/field_templates.json')
        source = (demo.ROOT / 'data/text/pokedex_rating.inc').read_text(errors='replace')
        symbols = set(re.findall(r'^([A-Za-z_]\w*)::', source, re.MULTILINE))
        self.assertEqual(25, len(symbols))
        self.assertTrue(symbols.issubset(templates))

    def test_gabby_and_ty_dialogue_is_bilingual(self):
        templates = validate.load(demo.ROOT / 'language_learning/field_templates.json')
        source = (demo.ROOT / 'data/text/gabby_and_ty.inc').read_text(errors='replace')
        symbols = set(re.findall(r'^([A-Za-z_]\w*)::', source, re.MULTILINE))
        self.assertEqual(48, len(symbols))
        self.assertTrue(symbols.issubset(templates))

    def test_all_tv_programs_are_bilingual(self):
        templates = validate.load(demo.ROOT / 'language_learning/field_templates.json')
        source = (demo.ROOT / 'data/text/tv.inc').read_text(errors='replace')
        symbols = re.findall(r'^([A-Za-z_]\w*)::', source, re.MULTILINE)
        self.assertEqual(133, len(symbols))
        self.assertTrue(set(symbols).issubset(templates))

    def test_pokemon_news_and_landmarks_are_bilingual(self):
        templates = validate.load(demo.ROOT / 'language_learning/field_templates.json')
        symbols = set()
        for name in ('pokemon_news.inc', 'landmarks.inc'):
            source = (demo.ROOT / 'data/text' / name).read_text(errors='replace')
            symbols.update(re.findall(r'^([A-Za-z_]\w*)::', source, re.MULTILINE))
        self.assertEqual(51, len(symbols))
        self.assertTrue(symbols.issubset(templates))

    def test_all_storyteller_legends_are_bilingual(self):
        templates = validate.load(demo.ROOT / 'language_learning/field_templates.json')
        source = (demo.ROOT / 'data/text/storyteller.inc').read_text(errors='replace')
        symbols = re.findall(r'^([A-Za-z_]\w*)::', source, re.MULTILINE)
        self.assertEqual(118, len(symbols))
        self.assertTrue(set(symbols).issubset(templates))

    def test_secret_base_trainers_are_bilingual(self):
        templates = validate.load(demo.ROOT / 'language_learning/field_templates.json')
        source = (demo.ROOT / 'data/text/secret_base_trainers.inc').read_text(errors='replace')
        symbols = set(re.findall(r'^([A-Za-z_]\w*)::', source, re.MULTILINE))
        self.assertEqual(66, len(symbols))
        self.assertTrue(symbols.issubset(templates))

    def test_big_barboach_prize_dialogue_is_bilingual(self):
        templates = validate.load(demo.ROOT / 'language_learning/field_templates.json')
        source = (demo.ROOT / 'data/text/barboach.inc').read_text(errors='replace')
        symbols = set(re.findall(r'^([A-Za-z_]\w*)::', source, re.MULTILINE))
        self.assertEqual(8, len(symbols))
        self.assertTrue(symbols.issubset(templates))

    def test_shared_profile_and_event_dialogue_is_bilingual(self):
        templates = validate.load(demo.ROOT / 'language_learning/field_templates.json')
        symbols = set()
        names = ('trader.inc', 'roulette.inc', 'mystery_event_club.inc',
                 'shoal_cave.inc', 'birch_speech.inc')
        for name in names:
            source = (demo.ROOT / 'data/text' / name).read_text(errors='replace')
            symbols.update(re.findall(r'^([A-Za-z_]\w*)::', source, re.MULTILINE))
        self.assertEqual(59, len(symbols))
        self.assertTrue(symbols.issubset(templates))

    def test_shared_character_events_are_bilingual(self):
        templates = validate.load(demo.ROOT / 'language_learning/field_templates.json')
        symbols = set()
        names = ('bard.inc', 'eon_ticket.inc', 'secret_power_tm.inc',
                 'hipster.inc', 'giddy.inc')
        for name in names:
            source = (demo.ROOT / 'data/text' / name).read_text(errors='replace')
            symbols.update(re.findall(r'^([A-Za-z_]\w*)::', source, re.MULTILINE))
        self.assertEqual(29, len(symbols))
        self.assertTrue(symbols.issubset(templates))

    def test_opening_and_coastal_route_trainers_are_bilingual(self):
        templates = validate.load(demo.ROOT / 'language_learning/field_templates.json')
        source = (demo.ROOT / 'data/text/trainers.inc').read_text(errors='replace')
        symbols = re.findall(r'^([A-Za-z_]\w*)::', source, re.MULTILINE)
        self.assertEqual(804, len(symbols))
        self.assertTrue(set(symbols).issubset(templates))

    def test_overlooked_event_and_error_text_is_bilingual(self):
        templates = validate.load(demo.ROOT / 'language_learning/field_templates.json')
        required = {
            'UnknownString_81C5033', 'UnknownString_81C5070',
            'UnknownString_81B7372', 'UnknownString_81C6D18',
            'Text_DiscountSaleToday', 'UnknownString_81BCE47',
            'UnknownString_81BCE7D', 'UnknownString_81BCEA4',
        }
        self.assertTrue(required.issubset(templates))
        for filename in ('eon_ticket.inc', 'pokeblocks.inc', 'save.inc',
                         'mart_clerk.inc', 'trainers.inc'):
            source = (demo.ROOT / 'data/text' / filename).read_text(errors='replace')
            local = required & set(re.findall(r'^([A-Za-z_]\w*)::', source, re.MULTILINE))
            required -= local
        self.assertFalse(required)

    def test_remaining_local_data_text_labels_are_intentional(self):
        templates = validate.load(demo.ROOT / 'language_learning/field_templates.json')
        covered = set(templates)
        covered.update(entry['base_symbol'] for entry in opening.load()['dialogues'])
        labels = []
        for path in (demo.ROOT / 'data/text').glob('*.inc'):
            source = path.read_text(errors='replace')
            for name, address in re.findall(
                    r'^([A-Za-z_]\w*)(?:::|:).*?@\s*([0-9A-Fa-f]+)',
                    source, re.MULTILINE):
                labels.append((path.name, name, address))
        covered_addresses = {address for _, name, address in labels if name in covered}
        dedicated_tables = {
            ('ability_names.inc', 'gAbilityNames'),
            ('ability_descriptions.inc', 'gAbilityDescriptions'),
            ('type_names.inc', 'gTypeNames'),
        }
        unused = {
            ('bard.inc', 'gTextBard_BardTesting'),
            ('mystery_event_club.inc', 'UnknownString_81B1F7A'),
            ('record_mix.inc', 'UnusedMixRecordsPromptText'),
            ('record_mix.inc', 'UnusedMixRecordsSeeYouAgainText'),
            ('sample_message.inc', 'Text_SampleMessage1'),
            ('sample_message.inc', 'Text_SampleMessage2'),
            ('sample_message.inc', 'Text_SampleMessage3'),
            ('secret_base_trainers.inc', 'UnknownString_81A19DF'),
            ('secret_base_trainers.inc', 'UnknownString_81A1AC6'),
        }
        unexpected = []
        for filename, name, address in labels:
            if name in covered or address in covered_addresses:
                continue
            if filename == 'ability_descriptions.inc' and name.startswith('gAbilityDescription_'):
                continue
            if filename == 'magma_awakening.inc':  # Ruby-only side of an assembly conditional.
                continue
            if (filename, name) in dedicated_tables or (filename, name) in unused:
                continue
            unexpected.append((filename, name))
        self.assertEqual([], unexpected)

    def test_common_services_are_bilingual(self):
        templates = validate.load(demo.ROOT / 'language_learning/field_templates.json')
        symbols = set()
        for name in ('save.inc', 'pc.inc', 'pkmn_center_nurse.inc',
                     'mart_clerk.inc', 'obtain_item.inc'):
            source = (demo.ROOT / 'data/text' / name).read_text(errors='replace')
            found = re.findall(r'^([A-Za-z_]\w*)::', source, re.MULTILINE)
            if name == 'obtain_item.inc':
                found = [symbol for symbol in found
                         if symbol in ('Text_TheBagIsFull', 'Text_TooBadBagIsFull')]
            symbols.update(found)
        self.assertEqual(26, len(symbols))
        self.assertTrue(symbols.issubset(templates))

    def test_easy_chat_group_names_are_bilingual(self):
        templates = validate.load(demo.ROOT / 'language_learning/field_templates.json')
        source = (demo.ROOT / 'data/text/easy_chat/group_name_strings.inc').read_text()
        symbols = re.findall(r'^([A-Za-z_]\w*)::', source, re.MULTILINE)
        self.assertEqual(22, len(symbols))
        self.assertTrue(set(symbols).issubset(templates))
        self.assertTrue(all(templates[symbol]['max_width'] == 88 for symbol in symbols))
        editor = (demo.ROOT / 'src/easy_chat_2.c').read_text(errors='replace')
        self.assertIn('Learner_Translate(gEasyChatGroupNames[group])', editor)

    def test_easy_chat_has_russian_words_for_every_general_group(self):
        words = validate.load(demo.ROOT / 'language_learning/easy_chat_ru.json')
        name_groups = {'pokemon', 'pokemon_2', 'move_1', 'move_2'}
        self.assertEqual(set(easy_chat.GROUPS) - name_groups, set(words))
        self.assertEqual(993, sum(len(group) for group in words.values()))
        self.assertTrue(all(word.strip() for group in words.values() for word in group))

    def test_easy_chat_uses_localized_national_species_and_moves(self):
        parts = ui.national_species_names(self.russian, self.latin, self.glyphs)
        table = parts[-1].splitlines()[2:]
        self.assertEqual(387, len(table))
        self.assertEqual('\t.4byte LearnerNationalName_ru_1, LearnerNationalName_de_1', table[1])
        self.assertEqual('\t.4byte 0, LearnerNationalName_de_25', table[25])
        self.assertTrue(all('LearnerNationalName_de_' in row for row in table[1:]))
        for dex_number, name in ((29, 'НИДОРАН♀'), (32, 'НИДОРАН♂')):
            label = f'LearnerNationalName_ru_{dex_number}'
            encoded = demo.message([name], self.russian, self.glyphs, 0, 88)
            self.assertIn(demo.assembly_bytes(label, encoded), parts)
        move_source = (demo.ROOT / 'src/data/text/move_names_en.h').read_text()
        moves = set(re.findall(r'\[(MOVE_\w+)\]', move_source)) - {'MOVE_NONE'}
        battle_names = validate.load(demo.ROOT / 'language_learning/battle_names.json')
        self.assertEqual(354, len(moves))
        self.assertTrue(moves.issubset(battle_names))

    def test_easy_chat_alphabet_uses_the_localized_letter_keys(self):
        output = easy_chat.alphabet_data(self.russian, self.latin, self.glyphs)
        for tag, mapping, groups in (
            ('ru', self.russian, ('ЕЁ', 'ИЙ', 'ШЩ')),
            ('de', self.latin, ('AÄ', 'OÖ', 'UÜ', 'Sß')),
        ):
            label = f'gLearnerEasyChatAlphabet_{tag}'
            table = next(part for part in output if part.startswith(label + '::'))
            buckets = [int(value, 16) for value in re.findall(r'0x[0-9A-F]{2}', table)]
            self.assertEqual(256, len(buckets))
            self.assertEqual(0, buckets[mapping['!']])
            for group in groups:
                index = easy_chat.ALPHABET_KEYS[tag].index(group) + 1
                self.assertTrue(all(buckets[mapping[letter]] == index for letter in group))

    def test_easy_chat_editor_prompts_and_titles_are_bilingual(self):
        templates = validate.load(demo.ROOT / 'language_learning/field_templates.json')
        easy_chat_sources = demo.ROOT / 'src'
        prompts = (easy_chat_sources / 'easy_chat_1.c').read_text(errors='replace')
        editor = (easy_chat_sources / 'easy_chat_2.c').read_text(errors='replace')
        symbols = set(re.findall(r'\bOtherText_\w+', prompts))
        symbols.update(re.findall(r'(?:sub_80E91B0\(|r4 = )(gOtherText_\w+)', editor))
        self.assertEqual(46, len(symbols))
        self.assertTrue(symbols.issubset(templates))
        for tag, mapping, glyphs, font in (
            ('ru', self.russian, self.glyphs, 0),
            ('de', self.latin, {}, 3),
        ):
            for first in ('OtherText_YourProfile', 'OtherText_NewSong', 'OtherText_TheAnswer'):
                second = 'OtherText_ConfirmTrendyPage2'
                line = f'{templates[first][tag]} {templates[second][tag]}'
                field_templates.compile_text(line, mapping, glyphs, font, {}, 176)

    def test_easy_chat_graphics_preserve_pixels_outside_the_labels(self):
        from PIL import Image

        for kind, labels in graphic_labels.EASY_CHAT_LABELS.items():
            path, _, size = graphic_labels.SHEETS[kind]
            with Image.open(demo.ROOT / path) as stock:
                for tag in ('ru', 'de'):
                    localized = graphic_labels.render(kind, tag)
                    self.assertEqual(size, localized.size)
                    self.assertEqual(stock.getpalette(), localized.getpalette())
                    for left, top, width, height, background, ink, *_ in labels:
                        crop = localized.crop((left, top, left + width, top + height))
                        colors = {color for _, color in crop.getcolors()}
                        self.assertIn(background, colors)
                        self.assertIn(ink, colors)
                        if kind == 'easy_chat_indicator':
                            self.assertIn(3, colors)
                        elif ink == 15:
                            self.assertIn(12, colors)
                    for y in range(size[1]):
                        for x in range(size[0]):
                            if stock.getpixel((x, y)) != localized.getpixel((x, y)):
                                self.assertTrue(any(left <= x < left + width and top <= y < top + height
                                                    for left, top, width, height, *_ in labels))

    def test_pokenav_buffered_labels_are_bilingual(self):
        templates = validate.load(demo.ROOT / 'language_learning/field_templates.json')
        symbols = ('gOtherText_Ribbons', 'gOtherText_Nature2',
                   'gOtherText_Number', 'gOtherText_InParty')
        self.assertTrue(set(symbols).issubset(templates))
        source = (demo.ROOT / 'src/pokenav.c').read_text()
        for symbol in symbols:
            self.assertIn(f'POKENAV_LEARNER_TEXT({symbol})', source)

    def test_pokenav_ribbon_descriptions_are_bilingual(self):
        templates = validate.load(demo.ROOT / 'language_learning/field_templates.json')
        symbols = set()
        for name in ('ribbon_descriptions_en.h', 'gift_ribbon_descriptions_en.h'):
            source = (demo.ROOT / 'src/data/text' / name).read_text()
            symbols.update(re.findall(r'(?:static )?const u8 (\w+)\[\] = _\(', source))
        self.assertEqual(66, len(symbols))
        self.assertTrue(symbols.issubset(templates))
        pokenav = (demo.ROOT / 'src/pokenav.c').read_text()
        self.assertEqual(2, pokenav.count('POKENAV_LEARNER_TEXT(gRibbonDescriptions['))
        self.assertEqual(2, pokenav.count('POKENAV_LEARNER_TEXT(gGiftRibbonDescriptions['))

    def test_trainer_eyes_catalogue_is_bilingual(self):
        entries = validate.load(demo.ROOT / 'language_learning/trainer_eyes.json')
        order, english = trainer_eyes.load_source('trainer_eye_descriptions_en.h')
        german_order, german = trainer_eyes.load_source('trainer_eye_descriptions_de.h')
        self.assertEqual(69, len(order))
        self.assertEqual(order, german_order)
        self.assertEqual(set(order), set(entries))
        self.assertTrue(all(len(lines) == 4 for lines in entries.values()))
        self.assertTrue(all(len(lines) == 4 for lines in english.values()))
        self.assertTrue(all(len(lines) == 4 for lines in german.values()))
        assembly = '\n'.join(trainer_eyes.generate(self.russian, self.latin, self.glyphs))
        self.assertIn('gLearnerTrainerEyeDescriptionCount::\n\t.2byte 69', assembly)
        self.assertNotIn('\t.4byte 0, 0', assembly)
        pokenav = (demo.ROOT / 'src/pokenav.c').read_text()
        self.assertIn('Learner_TrainerEyeDescription(trainerEyesId', pokenav)

    def test_pokenav_help_and_trainer_headings_are_bilingual(self):
        templates = validate.load(demo.ROOT / 'language_learning/field_templates.json')
        pokenav_before = (demo.ROOT / 'src/pokenav_before.c').read_text()
        help_symbols = set(re.findall(r'^\s+(PCText_\w+),$', pokenav_before, re.MULTILINE))
        heading_symbols = {
            'gOtherText_NumberRegistered', 'gOtherText_NumberBattles',
            'gOtherText_Strategy', 'gOtherText_TrainersPokemon',
            'gOtherText_SelfIntroduction',
        }
        self.assertEqual(16, len(help_symbols))
        self.assertTrue((help_symbols | heading_symbols).issubset(templates))
        source = (demo.ROOT / 'src/pokenav.c').read_text()
        self.assertIn('POKENAV_LEARNER_TEXT(pcText)', source)
        for symbol in heading_symbols:
            self.assertIn(f'POKENAV_LEARNER_TEXT({symbol})', source)

    def test_pokenav_field_controls_compile(self):
        clear = field_templates.compile_text('{CLEAR 0}Текст', self.russian,
                                             self.glyphs, 0, {}, 192)
        palette = field_templates.compile_text('{PALETTE 5}Текст', self.russian,
                                               self.glyphs, 0, {}, 192)
        self.assertIn([0xFC, 0x11, 0], [clear[i:i + 3] for i in range(len(clear) - 2)])
        self.assertIn([0xFC, 5, 5], [palette[i:i + 3] for i in range(len(palette) - 2)])

        clear_to = field_templates.compile_text('{CLEAR_TO 0x72}Текст', self.russian,
                                                self.glyphs, 0, {}, 192)
        pokeblock = field_templates.compile_text('{POKEBLOCK}', self.russian,
                                                 self.glyphs, 0, {}, 192)
        pause = field_templates.compile_text('{PAUSE 0x39}', self.latin,
                                             {}, 3, {}, 192)
        self.assertIn([0xFC, 0x13, 0x72],
                      [clear_to[i:i + 3] for i in range(len(clear_to) - 2)])
        self.assertIn([0x55, 0x56, 0x57, 0x58, 0x59],
                      [pokeblock[i:i + 5] for i in range(len(pokeblock) - 4)])
        self.assertIn([0xFC, 8, 0x39],
                      [pause[i:i + 3] for i in range(len(pause) - 2)])
        self.assertEqual(0, opening._template_width('{PAUSE 0x39}', self.latin, {}, {}))

    def test_trainer_card_and_battle_records_are_bilingual(self):
        templates = validate.load(demo.ROOT / 'language_learning/field_templates.json')
        trainer_symbols = {
            'gOtherText_FirstHOF', 'gOtherText_LinkCableBattles',
            'gOtherText_BattleTowerWinRecord', 'gOtherText_ContestRecord',
            'gOtherText_MixingRecord', 'gOtherText_TradeRecord',
        }
        battle_symbols = {
            'gOtherText_BattleResults', 'gOtherText_WinRecord',
            'gOtherText_WinLoseDraw', 'gOtherText_BattleTowerResults',
            'gOtherText_Lv50', 'gOtherText_Lv100', 'gOtherText_WinStreak',
            'gOtherText_Current', 'gOtherText_Record', 'gOtherText_Prev',
        }
        mixing_symbols = {
            'gOtherText_MixingRecordsWithFriend', 'gOtherText_MixingComplete',
        }
        self.assertTrue((trainer_symbols | battle_symbols | mixing_symbols).issubset(templates))
        easy_chat_words = easy_chat.generate(self.russian, self.latin, self.glyphs)
        greetings = easy_chat.GROUPS.index('greetings')
        for tag, word, mapping, glyphs, font in (
            ('ru', 'ЗДРАВСТВУЙ', self.russian, self.glyphs, 0),
            ('de', 'HALLO', self.latin, {}, 3),
        ):
            # EC_WORD_HELLO keeps index 0xF in the greeting group over the link.
            label = f'LearnerEasyChat_{tag}_{greetings}_15'
            self.assertIn(demo.assembly_bytes(label, demo.message([word], mapping, glyphs, font, 104)),
                          easy_chat_words)
        trainer = (demo.ROOT / 'src/trainer_card.c').read_text(errors='replace')
        battle = (demo.ROOT / 'src/battle_records.c').read_text(errors='replace')
        mixing = (demo.ROOT / 'src/record_mixing.c').read_text(errors='replace')
        for symbol in trainer_symbols:
            self.assertIn(f'TRAINER_CARD_LEARNER_TEXT({symbol})', trainer)
        for symbol in battle_symbols - {'gOtherText_Current', 'gOtherText_Record', 'gOtherText_Prev'}:
            self.assertIn(f'BATTLE_RECORD_LEARNER_TEXT({symbol})', battle)
        self.assertIn('BATTLE_RECORD_LEARNER_TEXT(str)', battle)
        for symbol in ('gOtherText_Current', 'gOtherText_Record', 'gOtherText_Prev'):
            self.assertIn(symbol, battle)
        for symbol in mixing_symbols:
            self.assertIn(f'RECORD_MIXING_LEARNER_TEXT({symbol})', mixing)

    def test_pokedex_search_and_summary_labels_are_bilingual(self):
        templates = validate.load(demo.ROOT / 'language_learning/field_templates.json')
        dex_symbols = {
            'gDexText_UnknownPoke', 'gDexText_CryOf',
            'gDexText_RegisterComplete', 'gDexText_Searching',
            'gDexText_SearchComplete', 'gDexText_NoMatching',
            'DexText_SearchForPoke', 'DexText_SwitchDex',
            'DexText_ReturnToDex', 'DexText_SelectDexMode',
            'DexText_SelectDexList', 'DexText_ListByABC',
            'DexText_ListByColor', 'DexText_ListByType',
            'DexText_ExecuteSearchSwitch', 'DexText_HoennDex',
            'DexText_NationalDex', 'DexText_NumericalMode',
            'DexText_ABCMode', 'DexText_HeaviestMode',
            'DexText_LightestMode', 'DexText_TallestMode',
            'DexText_SmallestMode', 'DexText_Red', 'DexText_Blue',
            'DexText_Yellow', 'DexText_Green', 'DexText_Black',
            'DexText_Brown', 'DexText_Purple', 'DexText_Gray',
            'DexText_White', 'DexText_Pink', 'DexText_HoennDex2',
            'DexText_NationalDex2', 'DexText_ListByNumber',
            'DexText_ListByABC2', 'DexText_ListByHeavyToLightest',
            'DexText_ListByLightToHeaviest', 'DexText_ListByTallToSmallest',
            'DexText_ListBySmallToTallest', 'DexText_DontSpecify',
            'DexText_None',
        }
        summary_symbols = {
            'OtherText_PokeInfo', 'OtherText_PokeSkills',
            'OtherText_BattleMoves', 'OtherText_ContestMoves',
            'OtherText_Switch', 'OtherText_Info',
            'gOtherText_CancelNoTerminator', 'gOtherText_OriginalTrainer',
            'gOtherText_ExpPoints', 'gOtherText_NextLv', 'gOtherText_HP',
            'gOtherText_Attack', 'gOtherText_Defense', 'gOtherText_SpAtk',
            'gOtherText_SpDef', 'gOtherText_Speed', 'gOtherText_Power2',
            'gOtherText_Accuracy2', 'gOtherText_Appeal2',
            'gOtherText_Jam2', 'gOtherText_Status',
            'gOtherText_EggLongTime', 'gOtherText_EggSomeTime',
            'gOtherText_EggSoon', 'gOtherText_EggAbout',
        }
        self.assertEqual(43, len(dex_symbols))
        self.assertEqual(25, len(summary_symbols))
        self.assertTrue((dex_symbols | summary_symbols).issubset(templates))
        pokedex = (demo.ROOT / 'src/pokedex.c').read_text(errors='replace')
        summary = (demo.ROOT / 'src/pokemon_summary_screen.c').read_text(errors='replace')
        self.assertIn('sub_8072AB0(DexLearnerText(str)', pokedex)
        self.assertIn('Menu_PrintText(DexLearnerText(r6[j].title)', pokedex)
        for symbol in ('gDexText_UnknownPoke', 'gDexText_CryOf',
                       'gDexText_RegisterComplete'):
            self.assertIn(f'DexLearnerText({symbol})', pokedex)
        for symbol in summary_symbols - {'OtherText_PokeInfo', 'OtherText_PokeSkills',
                                         'OtherText_BattleMoves', 'OtherText_ContestMoves',
                                         'OtherText_Switch', 'OtherText_Info'}:
            self.assertIn(symbol, summary)
        self.assertGreaterEqual(summary.count('SummaryLearnerText('), 40)

    def test_bag_actions_item_messages_and_return_labels_are_bilingual(self):
        templates = validate.load(demo.ROOT / 'language_learning/field_templates.json')
        symbols = {
            'OtherText_Use', 'OtherText_Toss', 'OtherText_Register',
            'OtherText_Give2', 'OtherText_CheckTag', 'OtherText_Confirm',
            'gOtherText_Walk', 'gOtherText_Check',
            'gOtherText_CancelWithTerminator', 'gOtherText_CloseBag',
            'gOtherText_ReturnTo', 'OtherText_TheField3',
            'OtherText_TheBattle', 'OtherText_ThePokeList',
            'OtherText_TheShop', 'OtherText_TheField',
            'OtherText_TheField2', 'OtherText_ThePC',
            'gOtherText_WhatWillYouDo2', 'gOtherText_SwitchWhichItem',
            'gOtherText_HowManyToToss', 'gOtherText_HowManyToDeposit',
            'gOtherText_NoRoomForItems', 'gOtherText_CantStoreSomeoneItem',
            'gOtherText_CantWriteMail', 'gOtherText_TooImportant',
            'gOtherText_UsedItem', 'gOtherText_RepelLingers',
            'gOtherText_UsedFlute', 'gOtherText_UsedRepel',
            'gOtherText_BoxIsFull', 'gOtherText_WontHaveAnyEffect',
            'gOtherText_BootedTM', 'gOtherText_BootedHM',
        }
        self.assertEqual(34, len(symbols))
        self.assertTrue(symbols.issubset(templates))
        bag = (demo.ROOT / 'src/item_menu.c').read_text(errors='replace')
        helpers = (demo.ROOT / 'src/menu_helpers.c').read_text(errors='replace')
        self.assertEqual(2, bag.count('BagLearnerText(gUnknown_0840E740[sReturnLocation])'))
        self.assertEqual(2, bag.count('BagLearnerText(gMoveNames['))
        self.assertEqual(2, bag.count('BagItemName(gCurrentBagPocketItemSlots[slot].itemId)'))
        self.assertIn('MenuPrintMessageDefaultCoords(MENU_HELPER_LEARNER_TEXT(str))', helpers)

    def test_pokemon_storage_actions_and_messages_are_bilingual(self):
        templates = validate.load(demo.ROOT / 'language_learning/field_templates.json')
        symbols = {
            'PCText_WithdrawPoke', 'PCText_MovePokeToParty',
            'PCText_DepositPoke', 'PCText_StorePokeInBox',
            'PCText_MovePoke', 'PCText_OrganizeBoxesParty',
            'PCText_SeeYa', 'PCText_ReturnToPrevMenu',
            'gPCText_OnlyOne', 'gPCText_PartyFull2', 'PCText_ExitBox',
            'PCText_WhatYouDo', 'PCText_PickATheme',
            'PCText_PickAWallpaper', 'PCText_IsSelected',
            'PCText_JumpToWhichBox', 'PCText_DepositInWhichBox',
            'PCText_WasDeposited', 'PCText_BoxIsFull',
            'PCText_ReleasePoke', 'PCText_WasReleased', 'PCText_ByeBye',
            'PCText_MarkPoke', 'PCText_LastPoke', 'PCText_PartyFull',
            'PCText_HoldingPoke', 'PCText_WhichOneWillTake',
            'PCText_CantReleaseEgg', 'PCText_ContinueBox',
            'PCText_CameBack', 'PCText_Worried', 'PCText_Surprise',
            'PCText_PleaseRemoveMail',
        }
        self.assertEqual(33, len(symbols))
        self.assertTrue(symbols.issubset(templates))
        storage = (demo.ROOT / 'src/pokemon_storage_system.c').read_text(errors='replace')
        actions = (demo.ROOT / 'src/pokemon_storage_system_2.c').read_text(errors='replace')
        self.assertGreaterEqual(storage.count('StorageLearnerText(gUnknown_083B600C['), 6)
        self.assertIn('return Learner_Translate(gPCStorageActionTexts[index].text);', actions)
        self.assertGreaterEqual(actions.count('StorageActionLearnerText(index)'), 8)

    def test_main_menu_hall_of_fame_and_region_map_are_bilingual(self):
        templates = validate.load(demo.ROOT / 'language_learning/field_templates.json')
        symbols = {
            'gMainMenuString_NewGame', 'gMainMenuString_Continue',
            'gMainMenuString_Option', 'gMainMenuString_MysteryEvents',
            'gMainMenuString_Player', 'gMainMenuString_Pokedex',
            'gMainMenuString_Time', 'gMainMenuString_Badges',
            'gMenuText_HOFSaving', 'gMenuText_HOFCorrupt',
            'gMenuText_HOFNumber', 'gMenuText_HOFCongratulations',
            'gOtherText_Number2', 'gOtherText_Level3', 'gOtherText_IDNumber',
            'gOtherText_Name', 'gOtherText_IDNumber2', 'gOtherText_FlyToWhere',
            'gOtherText_Ferry', 'gOtherText_SecretBase', 'gOtherText_Hideout',
        }
        self.assertTrue(symbols.issubset(templates))
        self.assertEqual({"ru": "ИМЯ", "de": "NAME"}, {
            tag: templates["gMainMenuString_Player"][tag] for tag in ("ru", "de")
        })
        self.assertEqual({"ru": "ВРЕМЯ", "de": "ZEIT"}, {
            tag: templates["gMainMenuString_Time"][tag] for tag in ("ru", "de")
        })
        self.assertLessEqual(templates["gMainMenuString_Player"]["max_width"], 48)
        self.assertLessEqual(templates["gMainMenuString_Time"]["max_width"], 48)
        self.assertLessEqual(len(templates["gMainMenuString_Player"]["de"]), 4)
        self.assertLessEqual(len(templates["gMainMenuString_Time"]["de"]), 4)
        strings = (demo.ROOT / 'src/strings.c').read_text(encoding='utf-8')
        self.assertIn('gMainMenuString_Player[] = _("NAME")', strings)
        self.assertIn('gMainMenuString_Time[] = _("ZEIT")', strings)
        self.assertNotIn('gMainMenuString_Player[] = _("SPIELER")', strings)
        self.assertNotIn('gMainMenuString_Time[] = _("SPIELZEIT")', strings)
        main_menu = (demo.ROOT / 'src/main_menu.c').read_text()
        self.assertIn('text = Learner_Translate(text);', main_menu)
        self.assertIn('Menu_PrintText(alignedPlayTime, 25, 3);', main_menu)
        for symbol in ('Player', 'Pokedex', 'Time', 'Badges'):
            label = 'PlayTime' if symbol == 'Time' else symbol
            self.assertIn(f'CONTINUE_LABEL(gMainMenuString_{symbol}, Save{label}Label)', main_menu)
        hall = (demo.ROOT / 'src/hall_of_fame.c').read_text()
        region = (demo.ROOT / 'src/region_map.c').read_text()
        self.assertGreaterEqual(hall.count('HOF_LEARNER_TEXT('), 11)
        self.assertEqual(6, region.count('REGION_MAP_LEARNER_TEXT('))

    def test_learner_rom_has_room_for_catalogue_and_graphics(self):
        makefile = (demo.ROOT / 'Makefile').read_text(encoding='utf-8')
        self.assertIn('ROM_PAD_TO := 0xA000000', makefile)
        self.assertIn('ROM_PAD_TO := 0x9000000', makefile)
        self.assertIn('s/0x8D00000/0x9000000/g', makefile)
        self.assertIn('--pad-to $(ROM_PAD_TO)', makefile)
        self.assertIn('$(LD_SCRIPT_SOURCE) Makefile', makefile)

    def test_font_bits_match_variable_width_renderer(self):
        for char, rows in self.glyphs.items():
            data = demo.encode_glyph(rows)
            self.assertEqual(16, len(data))
            for source, encoded in zip(rows, data[3:12]):
                rendered = "".join(str((encoded >> (7 - x)) & 1) for x in range(len(source)))
                self.assertEqual(source, rendered, char)
        self.assertEqual(0xF8, demo.encode_glyph(self.glyphs['П'])[3])

    def test_unknown_glyph_and_control_injection_rejected(self):
        for phrase in ("🙂", "Hello$", "{PLAYER}", "Hello\nworld"):
            with self.subTest(phrase=phrase), self.assertRaises(ValueError):
                demo.message([phrase], self.russian, self.glyphs, 0)

    def test_page_arrow_uses_native_shadowed_font(self):
        encoded = demo.message(["Привет", "дом"], self.russian, self.glyphs, 0)
        page = encoded.index(0xFB)
        self.assertEqual([0xFC, 6, 3, 0xFB, 0xFC, 6, 0], encoded[page - 3:page + 4])

    def test_wrapping_and_paging_prevent_overflow(self):
        phrase = "welcome " * 12
        lines = demo.wrap(phrase, self.latin, {})
        self.assertTrue(all(len(line) * 8 <= demo.MAX_LINE_WIDTH for line in lines))
        encoded = demo.message([phrase], self.latin, {}, 3)
        self.assertIn(0xFE, encoded)
        self.assertIn(0xFB, encoded)
        with self.assertRaises(ValueError):
            demo.message(["w" * 26], self.latin, {}, 3)
        with self.assertRaises(ValueError):
            demo.message(["hello world"] * 25, self.latin, {}, 3)

    def test_connected_catalogue_resolves_both_symbols(self):
        catalogue = validate.load(validate.ROOT / "integration/dialogue_catalog.json")
        validate.validate_sources(catalogue)
        for field, bad_value in [("symbol", "MissingSymbol"), ("base_text_symbol", "MissingText"), ("path", "../outside.inc")]:
            changed = copy.deepcopy(catalogue)
            changed["dialogues"][0]["source"][field] = bad_value
            with self.subTest(field=field), self.assertRaises(validate.ValidationError):
                validate.validate_sources(changed)


if __name__ == "__main__":
    unittest.main()
