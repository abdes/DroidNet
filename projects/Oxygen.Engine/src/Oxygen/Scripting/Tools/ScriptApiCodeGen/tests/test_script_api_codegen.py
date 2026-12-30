# ===-----------------------------------------------------------------------===#
# Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
# copy at https://opensource.org/licenses/BSD-3-Clause.
# SPDX-License-Identifier: BSD-3-Clause
# ===-----------------------------------------------------------------------===#

"""Generates from small headers, written here, that look like the engine's."""

# pyright: basic

from __future__ import annotations

import json
from pathlib import Path

import pytest
from oxytools.common import ToolError
from oxytools.libclang import load_clang
from script_api_codegen import cli, comments, model

SUPPORT = """\
#pragma once
namespace std {
template <typename T> class optional { T* value_; };
template <typename... T> struct tuple { constexpr tuple(T...) {} };
}
namespace oxygen::scripting::api {
template <int... kPhases> class Permit {};
using Asking = Permit<1, 2>;
template <typename T> class Changes;
struct Refusal {};
template <typename T, typename E> class Result {};
template <typename T> struct ScriptView {};
struct LuauType { const char* name; const char* definition; };
}
struct lua_State;
"""

ENGINE = """\
#pragma once
namespace oxygen::scene {
enum class Mobility { kRealtime, kBakedOnce };
struct Shadow {
  //! How far it is moved. More hides it.
  float bias = 0.0F;
};
struct LampSettings {
  static constexpr float kDefault = 1.0F;
  float range = kDefault;  // no documentation
  Mobility mobility {};
  Shadow shadow {};
};
class Node { int handle_; };
}
"""

API = """\
#pragma once
#include "Support.h"
#include "Engine.h"
namespace oxygen::scripting::api::scene {
using oxygen::scene::LampSettings;
using oxygen::scene::Node;
%s
}
"""

GOOD = """\
//! Changes the lamp.
//!
//! Says "no" when there is none.
auto UpdateLamp(const Asking& now, Node& self,
  const Changes<LampSettings>& changes) -> bool;
"""


@pytest.fixture(scope="session", autouse=True)
def _clang():
    try:
        load_clang()
    except (ImportError, ToolError) as error:
        pytest.skip(f"reading C++ needs LLVM: {error}", allow_module_level=False)


class Project:
    """A source tree with one or more headers of an API."""

    def __init__(self, root: Path) -> None:
        self.root = root
        self.api = root / "Api"
        self.module = self.api / "Home"
        self.bindings = root / "Bindings"
        self.module.mkdir(parents=True)
        self.bindings.mkdir()
        (self.module / "Support.h").write_text(SUPPORT, encoding="utf-8")
        (self.module / "Engine.h").write_text(ENGINE, encoding="utf-8")
        self.headers: list[Path] = []

    def declare(self, declarations: str, name: str = "Lamp") -> Path:
        header = self.module / f"{name}.h"
        header.write_text(API % declarations, encoding="utf-8", newline="\n")
        if header not in self.headers:
            self.headers.append(header)
        return header

    def job(self, libclang: str | None = None) -> cli.Job:
        return cli.Job(
            source_root=self.root,
            headers=tuple(self.headers),
            api_dir=self.api,
            bindings_dir=self.bindings,
            arguments=("-xc++", "-std=c++20"),
            libclang=libclang,
        )

    def generate(self) -> set[str]:
        return {path.name for path in cli.run(self.job())}

    def text(self, name: str) -> str:
        return self.path(name).read_text(encoding="utf-8")

    def path(self, name: str) -> Path:
        own = self.module / name
        return own if own.exists() else self.api / name

    def snapshot(self) -> dict[Path, bytes]:
        return {p: p.read_bytes() for p in self.root.rglob("Generated.*")}


@pytest.fixture
def project(tmp_path: Path) -> Project:
    return Project(tmp_path.resolve())


def faults(project: Project) -> list[model.Fault]:
    before = project.snapshot()
    with pytest.raises(model.ApiError) as error:
        project.generate()
    assert project.snapshot() == before, "a refused API must change no file"
    return list(error.value.faults)


def test_writes_names_of_functions_settings_and_words(project: Project) -> None:
    project.declare(GOOD)
    assert project.generate() == {
        "Generated.Lamp.h",
        "Generated.Lamp.cpp",
        "Generated.ScriptApi.h",
        "Generated.Manifest.json",
    }
    names = project.text("Generated.Lamp.h")
    assert '.name = "update_lamp"' in names
    assert '.parameters = { "self", "changes" }' in names
    assert '"Changes the lamp.\\n\\nSays \\"no\\" when there is none."' in names
    assert 'Word { "baked_once", Choice::kBakedOnce }' in names
    assert 'Field<&Settings::range> { "range", "" }' in names
    assert '"How far it is moved. More hides it."' in names
    assert "Function<kSceneNodeUpdateLamp> {}" in names
    assert "kDefault" not in names
    assert 'kPath = "scene"' in names


def test_defines_a_type_before_the_one_that_holds_it(project: Project) -> None:
    project.declare(GOOD)
    project.generate()
    names = project.text("Generated.Lamp.h")
    assert names.index("Fields<oxygen::scene::Shadow>") < names.index(
        "Fields<oxygen::scene::LampSettings>"
    )
    assert "scene::Node>" not in names, "a class that hides something is no table"


def test_a_new_setting_is_one_new_field(project: Project) -> None:
    project.declare(GOOD)
    project.generate()
    before = project.text("Generated.Lamp.h").splitlines()
    engine = project.module / "Engine.h"
    engine.write_text(
        ENGINE.replace("Shadow shadow {};", "Shadow shadow {};\n  float flicker_hz;"),
        encoding="utf-8",
    )
    assert "Generated.ScriptApi.h" not in project.generate()
    after = project.text("Generated.Lamp.h").splitlines()
    new = '    Field<&Settings::flicker_hz> { "flicker_hz", "" },'
    assert [line for line in after if line not in before] == [new]


HANDLES = """\
class Lamp { int node_; };
//! The lamp of the node.
auto GetLamp(const Asking& now, const Node& self) -> std::optional<Lamp>;
//! How the lamp is called.
auto GetName(const Asking& now, const Lamp& self) -> std::optional<int>;
//! Calls the lamp something else.
auto SetName(const Asking& now, Lamp& self, int name) -> bool;
//! How the node is called.
auto GetName(const Asking& now, const Node& self) -> std::optional<int>;
//! What can be set.
auto GetSettings(const Asking& now, const Lamp& self)
  -> std::optional<LampSettings>;
//! Changes several.
auto SetSettings(const Asking& now, Lamp& self,
  const Changes<LampSettings>& changes) -> bool;
//! One of several.
auto GetBulb(const Asking& now, const Lamp& self, int index) -> bool;
"""


def test_get_and_set_are_properties_of_a_handle(project: Project) -> None:
    project.declare(HANDLES)
    project.generate()
    names = project.text("Generated.Lamp.h")
    listed = names.partition("kMembers = std::tuple {\n")[2].partition("  };")[0]
    assert [line.strip() for line in listed.splitlines()] == [
        "Property<kSceneNodeGetLamp> {},",
        "Property<kSceneLampGetName, kSceneLampSetName> {},",
        "Property<kSceneNodeGetName> {},",
        "SettingProperties<kSceneLampGetSettings, kSceneLampSetSettings> {},",
        "Function<kSceneLampGetBulb> {},",
    ]
    lamp = "oxygen::scripting::api::scene::Lamp"
    getter = "&oxygen::scripting::api::scene::GetName"
    assert f"For<const {lamp} &>({getter})" in names, "chosen among overloads"
    assert f"For<const oxygen::scene::Node &>({getter})" in names
    assert '.name = "set",' in names and '.name = "get_bulb",' in names
    for full_name in ("Lamp:set", "Lamp:get_bulb", "Lamp.name", "Node.lamp"):
        assert f'.full_name = "{full_name}"' in names


def test_what_has_nothing_to_read_is_only_set(project: Project) -> None:
    project.declare(
        "//! Paints all of it.\n//! \\write_only\n"
        "auto SetPaint(const Asking& now, Node& self, int paint) -> bool;\n"
    )
    project.generate()
    names = project.text("Generated.Lamp.h")
    assert "WriteOnlyProperty<kSceneNodeSetPaint> {}," in names
    assert '.full_name = "Node.paint"' in names
    assert '.comment = "Paints all of it."' in names


def test_what_can_be_refused_is_a_method_beside_the_property(
    project: Project,
) -> None:
    project.declare(
        "//! Where it hangs.\n"
        "auto GetHook(const Asking& now, const Node& self) -> int;\n"
        "//! Hangs it elsewhere.\n"
        "auto SetHook(const Asking& now, Node& self, int hook)\n"
        "  -> Result<int, Refusal>;\n"
    )
    project.generate()
    names = project.text("Generated.Lamp.h")
    assert '.full_name = "Node.hook"' in names
    assert '.full_name = "Node:set_hook"' in names
    assert "Property<kSceneNodeGetHook> {}," in names


def test_constants_operators_and_functions_for_luau(project: Project) -> None:
    project.declare(
        "struct Axes { float up; };\n"
        "//! The world.\ninline constexpr Axes kWorld { 1.0F };\n"
        'inline constexpr LuauType kOptions { "Options", "{ a: number? }" };\n'
        "class Turn { int angle_; };\n"
        "//! Writes all.\n//!\n//! \\luau (first: string,\n//!   ...any) -> ()\n"
        "auto Write(lua_State* state) -> int;\n"
        "//! Joins two.\n//! \\operator Turn.__mul\n"
        "auto Join(const Asking& now, const Turn& a, const Turn& b) -> Turn;\n"
        "//! Turns back.\n//! \\operator Turn.__unm\n"
        "auto Back(const Asking& now, const Turn& self) -> Turn;"
    )
    project.generate()
    names = project.text("Generated.Lamp.h")
    listed = names.partition("kMembers = std::tuple {\n")[2].partition("  };")[0]
    turn = "oxygen::scripting::api::scene::Turn"
    assert [line.strip() for line in listed.splitlines()] == [
        "Constant<kSceneWorld> {},",
        "TypeAlias<oxygen::scripting::api::scene::kOptions> {},",
        "LuauFunction<kSceneWrite> {},",
        'Operator<kSceneJoin, Turn> { "__mul" },',
        f'Operator<kSceneTurnBack, {turn}> {{ "__unm" }},',
    ]
    assert '.type = "(first: string, ...any) -> ()"' in names
    assert '.full_name = "oxygen.scene.write"' in names
    assert '.full_name = "Turn.__mul"' in names, "it has no name but the operator"
    assert '.comment = "Writes all."' in names, "a tag is no part of the comment"
    assert "struct Fields<oxygen::scripting::api::scene::Axes>" in names
    assert '.name = "world"' in names


def test_what_stands_in_no_area_is_in_the_table_oxygen(project: Project) -> None:
    project.declare(
        "}\nnamespace oxygen::scripting::api {\n"
        "//! A.\nauto Declare(const Asking& now) -> bool;"
    )
    project.generate()
    names = project.text("Generated.Lamp.h")
    assert 'kPath = ""' in names and '.name = "declare"' in names


def test_a_constant_in_no_area_has_a_name_of_its_own(project: Project) -> None:
    project.root.joinpath("Api/Home/Root.h").write_text(
        '#pragma once\n#include "Support.h"\n'
        "namespace oxygen::scripting::api {\n"
        "//! How many there are.\ninline constexpr int kLimit = 4;\n}\n",
        encoding="utf-8",
    )
    project.headers.append(project.module / "Root.h")
    project.generate()
    names = project.text("Generated.Root.h")
    assert "inline constexpr auto kOxygenLimit" in names
    assert '.name = "limit",' in names


def test_each_folder_is_a_module(project: Project) -> None:
    project.declare(GOOD)
    project.generate()
    api = project.text("Generated.ScriptApi.h")
    assert "auto DescribeHomeLamp()" in api and "kHomeAreas" in api
    assert '{ "lamp", bridge::RegisterArea<DescribeHomeLamp>' in api
    assert "Handles.h" not in project.text("Generated.Lamp.cpp")

    (project.module / "Handles.h").write_text("", encoding="utf-8")
    project.declare(GOOD.replace("Changes", "Alters", 1))
    project.generate()
    assert "Api/Home/Handles.h>" in project.text("Generated.Lamp.cpp")


def test_follows_the_kinds_of_a_variant(project: Project) -> None:
    project.declare(
        "template <typename... Kinds> class Variant { int kind_; };\n"
        "struct Beam { float width; };\n"
        "//! A.\nauto F(const Asking& now, const Variant<LampSettings, Beam>& of)"
        " -> bool;"
    )
    project.generate()
    names = project.text("Generated.Lamp.h")
    assert "struct Fields<oxygen::scene::LampSettings>" in names
    assert "struct Fields<oxygen::scripting::api::scene::Beam>" in names


def test_hides_fields_and_words(project: Project) -> None:
    project.declare(
        GOOD + "}\nnamespace oxygen::scripting::api {\n"
        "template <> struct ScriptView<scene::LampSettings> {\n"
        "  static constexpr auto kHidden = std::tuple {\n"
        "    &scene::LampSettings::range, &scene::LampSettings::shadow };\n};\n"
        "template <> struct ScriptView<oxygen::scene::Mobility> {\n"
        "  static constexpr auto kHidden\n"
        "    = std::tuple { oxygen::scene::Mobility::kBakedOnce };\n};"
    )
    project.generate()
    for name in ("Generated.Lamp.h", "Generated.Lamp.cpp"):
        text = project.text(name)
        assert "mobility" in text and "range" not in text and "hadow" not in text
    names = project.text("Generated.Lamp.h")
    assert '"realtime"' in names and "baked" not in names
    hidden = project.text("Generated.Manifest.json")

    project.declare(GOOD)
    project.generate()
    assert "&Settings::range" in project.text("Generated.Lamp.h")
    assert project.text("Generated.Manifest.json") != hidden


@pytest.mark.parametrize(
    ("hidden", "reason"),
    [
        ("std::tuple { 1 }", "names no field and no enumerator"),
        ("std::tuple { &scene::LampSettings::gone }", "gone"),
    ],
)
def test_refuses_to_hide_what_is_not_there(
    project: Project, hidden: str, reason: str
) -> None:
    header = project.declare(
        GOOD + "}\nnamespace oxygen::scripting::api {\n"
        "template <> struct ScriptView<scene::LampSettings> {\n"
        f"  static constexpr auto kHidden = {hidden};\n}};"
    )
    found = faults(project)
    assert found[0].position.path == header and reason in found[0].message


def test_a_struct_can_hold_a_list_of_itself(project: Project) -> None:
    project.declare(
        "template <typename T> class List { T* items_; };\n"
        "struct Tree { int age; List<Tree> below; };\n"
        "//! A.\nauto F(const Asking& now, const Tree& tree) -> bool;"
    )
    project.generate()
    assert project.text("Generated.Lamp.h").count("struct Fields<") == 1


def test_refuses_a_function_in_a_header_that_is_not_read(project: Project) -> None:
    other = project.module / "Other.h"
    other.write_text(
        API % "//! B.\nauto Forgotten(const Asking& now) -> bool;", encoding="utf-8"
    )
    project.declare(
        '}\n#include "Other.h"\nnamespace oxygen::scripting::api::scene {\n' + GOOD
    )
    (fault,) = faults(project)
    assert fault.position.path == other
    assert "'Forgotten' is in a header that is not read" in fault.message


def test_needs_no_clang_while_nothing_has_changed(project: Project) -> None:
    project.declare(GOOD)
    project.generate()
    missing = str(project.root / "no_libclang.dll")
    assert cli.run(project.job(missing)) == []

    header = project.headers[0]
    header.write_bytes(header.read_bytes().replace(b"\n", b"\r\n"))
    assert cli.run(project.job(missing)) == [], "only the line endings differ"

    project.declare(GOOD.replace("Changes the lamp", "Alters the lamp"))
    with pytest.raises(cli.ClangMissingError, match=r"Api/Home/Lamp\.h has changed"):
        cli.run(project.job(missing))


@pytest.mark.parametrize(
    "damage",
    [
        pytest.param(lambda text: text + "// corrected by hand\n", id="by-hand"),
        pytest.param(lambda text: "<<<<<<< ours\n" + text, id="conflict"),
    ],
)
@pytest.mark.parametrize("name", ["Generated.Lamp.h", "Generated.Manifest.json"])
def test_puts_a_damaged_file_back(project: Project, name: str, damage) -> None:
    project.declare(GOOD)
    project.generate()
    before = project.snapshot()
    project.path(name).write_text(damage(project.text(name)), encoding="utf-8")
    assert name in project.generate()
    assert project.snapshot() == before


def test_a_shared_type_belongs_to_one_header(project: Project) -> None:
    project.declare(GOOD, "Beacon")
    project.declare(GOOD.replace("UpdateLamp", "SwapLamp"), "Lamp")
    project.generate()
    assert "struct Fields<" in project.text("Generated.Beacon.h")
    lamp = project.text("Generated.Lamp.h")
    assert "struct Fields<" not in lamp
    assert "Api/Home/Generated.Beacon.h>" in lamp


def test_removes_the_files_of_a_header_that_is_gone(project: Project) -> None:
    project.declare(GOOD, "Beacon")
    project.declare(GOOD.replace("UpdateLamp", "SwapLamp"), "Lamp")
    project.generate()
    project.headers.pop(0).unlink()
    project.generate()
    assert not list(project.root.rglob("Generated.Beacon.*"))
    assert "struct Fields<" in project.text("Generated.Lamp.h")


@pytest.mark.parametrize(
    ("declaration", "reason"),
    [
        ("//! A.\nauto F(int count) -> bool;", "must be a permit"),
        ("//! A.\nauto F(Asking& now) -> bool;", "must be a permit"),
        ("auto F(const Asking& now) -> bool;", "has no comment"),
        ("//! A.\nauto F(const Asking& now, int) -> bool;", "has no name"),
        ("//! A.\nauto F(const Asking& now, int a = 1) -> bool;", "default argument"),
        (
            "//! A.\nauto F(const Asking& now, int a, Node& self) -> bool;",
            "right after",
        ),
        (
            "//! A.\ntemplate <class T> auto F(const Asking& now, T a) -> bool;",
            "template",
        ),
        (
            "//! A.\nauto F(const Asking& now, int a) -> bool;\n"
            "//! B.\nauto F(const Asking& now, bool a) -> bool;",
            "both 'f' in a script",
        ),
        (
            "}\nnamespace oxygen::scripting::api::audio {\n"
            "//! A.\nauto F(const Asking& now) -> bool;",
            "Give each area a header",
        ),
        ("//! A.\nauto F(lua_State* state) -> int;", "Add its type to the comment"),
        ("//! \\luau () -> ()\nauto F(lua_State* state) -> int;", "has no comment"),
        (
            "//! A.\n//! \\luau () -> ()\nauto F(const Asking& now) -> bool;",
            "its declaration has one too",
        ),
        (
            "//! A.\n//! \\operator mul\nauto F(const Asking& now) -> bool;",
            "names no operator",
        ),
        ("//! A.\ninline constexpr int world = 1;", "is no constant"),
        ("//! A.\ninline int kWorld = 1;", "is no constant"),
        ("inline constexpr int kWorld = 1;", "has no comment"),
        (
            "//! A.\nauto SetX(const Asking& now, Node& self, int x) -> bool;",
            "has no 'GetX'",
        ),
        (
            "//! A.\nauto GetX(const Asking& now, const Node& self) -> int;\n"
            "//! B.\n//! \\write_only\n"
            "auto SetX(const Asking& now, Node& self, int x) -> bool;",
            "has no getter",
        ),
        (
            "//! A.\n//! \\write_only\nauto F(const Asking& now) -> bool;",
            "is for a setter",
        ),
        (
            "//! A.\nauto GetSettings(const Asking& now, const Node& self) -> bool;",
            "has no 'SetSettings'",
        ),
        (
            "//! A.\nauto GetX(const Asking& now, const Node& self) -> bool;\n"
            "//! B.\nauto X(const Asking& now, const Node& self) -> bool;",
            "both 'x' in a script",
        ),
        (
            "enum class E { kOneTwo, kOne_two };\n"
            "//! A.\nauto F(const Asking& now, E e) -> bool;",
            "both 'one_two' in a script",
        ),
    ],
)
def test_refuses_with_the_place_and_the_reason(
    project: Project, declaration: str, reason: str
) -> None:
    project.declare(GOOD)
    project.generate()
    header = project.declare(GOOD + declaration)
    found = faults(project)
    assert any(reason in fault.message for fault in found), found
    assert all(fault.position.path == header for fault in found)
    assert str(found[0]).startswith(f"{header}({found[0].position.line}): error: ")


def test_reports_every_fault_at_once(project: Project) -> None:
    project.declare("auto F(int a) -> bool;\n\nauto G(int a) -> bool;")
    assert len(faults(project)) == 4


def test_reports_what_does_not_compile(project: Project) -> None:
    header = project.declare("//! A.\nauto F(const Asking& now, Unknown a) -> bool;")
    (fault,) = faults(project)
    assert fault.position.path == header and "Unknown" in fault.message


def test_command_line_reports_and_writes_the_depfile(
    project: Project, capsys: pytest.CaptureFixture[str]
) -> None:
    header = project.declare(GOOD)
    arguments = project.root / "arguments.txt"
    arguments.write_text("-xc++\n\n-std=c++20\n", encoding="utf-8")
    depfile = project.root / "out" / "api.d"
    command = [
        *("--source-root", str(project.root), "--header", str(header)),
        *("--api-dir", str(project.api), "--bindings-dir", str(project.bindings)),
        *("--arguments-file", str(arguments)),
        *("--depfile", str(depfile), "--depfile-target", "api.stamp"),
    ]
    assert cli.main(command) == 0
    dependencies = depfile.read_text(encoding="utf-8")
    assert dependencies.startswith("api.stamp: ") and "Engine.h" in dependencies
    assert cli.main(command) == 0
    assert "Up to date" in capsys.readouterr().out

    project.declare("auto F(int a) -> bool;")
    assert cli.main(command) == 1
    assert "Lamp.h(" in capsys.readouterr().err


def test_manifest_has_paths_below_the_root_only(project: Project) -> None:
    project.declare(GOOD)
    project.generate()
    manifest = json.loads(project.text("Generated.Manifest.json"))
    assert set(manifest["sources"]) == {"Api/Home/Lamp.h", "Api/Home/Engine.h"}
    assert str(project.root) not in json.dumps(manifest)


@pytest.mark.parametrize(
    ("name", "expected"),
    [
        ("SetLocalPosition", "set_local_position"),
        ("AabbClamp", "aabb_clamp"),
        ("GetHTTPName", "get_http_name"),
        ("Level2Up", "level2_up"),
        ("plain", "plain"),
    ],
)
def test_snake_case(name: str, expected: str) -> None:
    assert model.snake_case(name) == expected


@pytest.mark.parametrize(
    ("raw", "expected"),
    [
        (None, ""),
        ("//! One\n//! line. Two.", "One line. Two."),
        ("/*!\n * Some of it.\n * More.\n */", "Some of it. More."),
        ("//! No mark\n//!\n//! Next.", "No mark\n\nNext."),
        ("//!< Behind it.", "Behind it."),
    ],
)
def test_comment_text(raw: str | None, expected: str) -> None:
    assert comments.text(raw) == expected
