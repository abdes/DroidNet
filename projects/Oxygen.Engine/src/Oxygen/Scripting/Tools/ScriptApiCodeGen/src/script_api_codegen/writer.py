# ===-----------------------------------------------------------------------===#
# Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
# copy at https://opensource.org/licenses/BSD-3-Clause.
# SPDX-License-Identifier: BSD-3-Clause
# ===-----------------------------------------------------------------------===#

"""Writes the names of the script API as C++."""

# pyright: strict

from __future__ import annotations

import re
from collections.abc import Iterable, Iterator
from pathlib import Path

from . import model

_LICENSE = """\
//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//
"""

_ADVICE = "Use a type that has a conversion, or write one"

#: Where the list of all described headers goes.
DECLARATIONS_FILE = "Generated.ScriptApi.h"


def names_file(header: Path) -> Path:
    """The file with the names of a header of the API, beside it."""
    return header.with_name(f"Generated.{header.stem}.h")


def bindings_file(header: Path) -> Path:
    """The file that binds a header of the API to Luau, beside it."""
    return header.with_name(f"Generated.{header.stem}.cpp")


def render_names(header: model.ApiHeader, source_root: Path, bindings_dir: Path) -> str:
    """The names of the functions, settings and words of one header."""
    includes = [
        bindings_dir / "Vocabulary/Names.h",
        header.path,
        *(names_file(path) for path in header.borrows_from),
    ]
    return _file(
        header.path.name,
        [
            "#pragma once",
            "",
            "#include <array>",
            "#include <tuple>",
            "",
            *(_include(source_root, path) for path in sorted(includes)),
            "",
            f"namespace {'::'.join(model.API_NAMESPACE)} {{",
            "",
            *_separated(_render_type(t) for t in header.types),
            *_separated(_render_constant(c) for c in header.constants),
            *_separated(_render_function(f) for f in header.functions),
            f"//! What `{header.path.name}` declares.",
            f"struct {header.name} {{",
            f"  static constexpr const char* kPath = {_literal(header.area)};",
            "  static constexpr auto kMembers = std::tuple {",
            *(f"    {_member(member)}," for member in header.members),
            "  };",
            "};",
            "",
            f"}} // namespace {'::'.join(model.API_NAMESPACE)}",
        ],
    )


def render_bindings(
    header: model.ApiHeader, source_root: Path, api_dir: Path, bindings_dir: Path
) -> str:
    """The checks of one header, and its description for the registry."""
    includes = [
        api_dir / DECLARATIONS_FILE,
        names_file(header.path),
        bindings_dir / "Bridge/Description.h",
    ]
    # How scripts hold the types of the module.
    handles = header.path.with_name("Handles.h")
    if handles.is_file():
        includes.append(handles)
    checks = [
        *(c for t in header.types for c in _type_checks(t)),
        *(c for f in header.functions for c in _function_checks(f)),
    ]
    return _file(
        header.path.name,
        [
            *(_include(source_root, path) for path in sorted(includes)),
            "",
            "namespace oxygen::scripting::bindings {",
            "",
            *checks,
            *([""] if checks else []),
            f"auto Describe{header.name}()",
            "  -> std::span<const BindingNamespaceDescription>",
            "{",
            f"  return bridge::Describe<api::{header.name}>();",
            "}",
            "",
            "} // namespace oxygen::scripting::bindings",
        ],
    )


def render_declarations(
    headers: Iterable[model.ApiHeader], source_root: Path, bindings_dir: Path
) -> str:
    """What each module registers: one row for each of its headers."""
    modules: dict[str, list[model.ApiHeader]] = {}
    ordered = sorted(headers, key=lambda header: header.name)
    for header in ordered:
        modules.setdefault(header.module, []).append(header)
    return _file(
        "the headers of the script API",
        [
            "#pragma once",
            "",
            "#include <array>",
            "#include <span>",
            "",
            _include(source_root, bindings_dir / "Bridge/Members.h"),
            _include(source_root, bindings_dir / "Contracts/BindingDescription.h"),
            "",
            "namespace oxygen::scripting::bindings {",
            "",
            *(
                line
                for header in ordered
                for line in (
                    f"auto Describe{header.name}()",
                    "  -> std::span<const BindingNamespaceDescription>;",
                )
            ),
            "",
            *_separated(_render_module(name, own) for name, own in modules.items()),
            "} // namespace oxygen::scripting::bindings",
        ],
    )


def _file(origin: str, lines: Iterable[str]) -> str:
    return (
        _LICENSE
        + f"\n// Written by ScriptApiCodeGen from {origin}. Do not edit.\n"
        + "// clang-format off\n\n"
        + "\n".join(lines)
        + "\n"
    )


def _render_type(script_type: model.ScriptType) -> list[str]:
    match script_type:
        case model.Settings(fields=fields):
            return [
                f"template <> struct Fields<{script_type.cpp_name}> {{",
                f"  using Settings = {script_type.cpp_name};",
                f"  static constexpr const char* kName = {_literal(script_type.name)};",
                "  static constexpr auto kAll = std::tuple {",
                *(
                    f"    Field<&Settings::{field.name}> {{ {_literal(field.name)},"
                    + ("\n      " if field.comment else " ")
                    + f"{_literal(field.comment)} }},"
                    for field in fields
                ),
                "  };",
                "};",
            ]
        case model.Choice(words=words):
            return [
                f"template <> struct Words<{script_type.cpp_name}> {{",
                f"  using Choice = {script_type.cpp_name};",
                f"  static constexpr const char* kName = {_literal(script_type.name)};",
                "  static constexpr auto kAll = std::array {",
                *(
                    f"    Word {{ {_literal(word.name)}, Choice::{word.cpp_name} }},"
                    for word in words
                ),
                "  };",
                "};",
            ]


def _member(member: model.Member) -> str:
    match member:
        case model.Method(function=function):
            kind = "LuauFunction" if function.luau_type else "Function"
            return f"{kind}<{_constant(function)}> {{}}"
        case model.Operator(function=function):
            assert function.operator is not None
            name = _literal(function.operator[1])
            return f"Operator<{_constant(function)}, {member.operand}> {{ {name} }}"
        case model.Constant(cpp_name=cpp_name):
            return f"Constant<{_names_constant(cpp_name)}> {{}}"
        case model.TypeAlias(cpp_name=cpp_name):
            return f"TypeAlias<{cpp_name}> {{}}"
        case model.Property(getter=getter, setter=setter):
            functions = [getter] if setter is None else [getter, setter]
            return f"Property<{', '.join(_constant(f) for f in functions)}> {{}}"
        case model.WriteOnlyProperty(setter=setter):
            return f"WriteOnlyProperty<{_constant(setter)}> {{}}"
        case model.SettingProperties(getter=getter, setter=setter):
            names = f"{_constant(getter)}, {_constant(setter)}"
            return f"SettingProperties<{names}> {{}}"


def _render_module(name: str, headers: Iterable[model.ApiHeader]) -> list[str]:
    return [
        f"//! What scripts get from the headers in the folder `{name}`.",
        f"inline constexpr auto k{name}Areas = std::to_array<BindingNamespace>({{",
        *(
            f"  {{ {_literal(header.registration)}, "
            f"bridge::RegisterArea<Describe{header.name}>, Describe{header.name} }},"
            for header in headers
        ),
        "});",
    ]


def _include(source_root: Path, path: Path) -> str:
    return f"#include <{path.relative_to(source_root).as_posix()}>"


def _render_constant(constant: model.Constant) -> list[str]:
    return [
        f"inline constexpr auto {_names_constant(constant.cpp_name)}",
        f"  = ConstantNames<&{constant.cpp_name}> {{",
        f"      .name = {_literal(constant.name)},",
        f"      .comment = {_literal(constant.comment)},",
        "    };",
    ]


def _render_function(function: model.Function) -> list[str]:
    if function.luau_type:
        return [
            f"inline constexpr auto {_constant(function)}",
            f"  = LuauFunctionNames<&{function.cpp_name}> {{",
            f"      .name = {_literal(function.name)},",
            f"      .full_name = {_literal(function.full_name)},",
            f"      .type = {_literal(function.luau_type)},",
            f"      .comment = {_literal(function.comment)},",
            "    };",
        ]
    parameters = ", ".join(_literal(p.name) for p in function.parameters)
    pointer = f"&{function.cpp_name}"
    if function.self_type:
        # Another handle may have a function with this name.
        pointer = f"For<{function.self_type}>({pointer})"
    return [
        f"inline constexpr auto {_constant(function)}",
        f"  = FunctionNames<{pointer}> {{",
        f"      .name = {_literal(function.name)},",
        f"      .full_name = {_literal(function.full_name)},",
        f"      .parameters = {{ {parameters} }},",
        f"      .comment = {_literal(function.comment)},",
        "    };",
    ]


def _type_checks(script_type: model.ScriptType) -> Iterator[str]:
    if isinstance(script_type, model.Settings):
        for field in script_type.fields:
            member = f"{script_type.cpp_name}::{field.name}"
            yield from _check(
                f"bridge::IsSetting<decltype({member})>",
                f"{script_type.name}::{field.name} is a {field.type_name}, which "
                "scripts cannot have. Use a type that has a conversion, write one, "
                "or hide the field in a ScriptView",
            )


def _function_checks(function: model.Function) -> Iterator[str]:
    if function.luau_type:
        return
    name = model.unqualified(function.cpp_name)
    for order, parameter in enumerate(function.parameters):
        yield from _check(
            f"bridge::IsParameter<api::{_constant(function)}, {order}>",
            f"'{parameter.name}' of {name} is a {parameter.type_name}, which "
            f"scripts cannot give. {_ADVICE}",
        )
    yield from _check(
        f"bridge::IsAnswer<api::{_constant(function)}>",
        f"{name} returns a {function.result_type}, which scripts cannot get. {_ADVICE}",
    )


def _check(condition: str, message: str) -> list[str]:
    return [f"static_assert({condition},", f"  {_literal(message)});"]


def _constant(function: model.Function) -> str:
    """The generated constant: `kSceneLightGetKind` of `scene`, for a `Light`."""
    return _names_constant(function.cpp_name, function.handle)


def _names_constant(cpp_name: str, handle: str = "") -> str:
    area = model.area_of(cpp_name).split(".")
    name = model.unqualified(cpp_name)
    if re.match(r"k[A-Z]", name):
        # `kScene` of no area would get its own name.
        name = name[1:] if area[0] else f"Oxygen{name[1:]}"
    return "k" + "".join(p[:1].upper() + p[1:] for p in (*area, handle, name))


def _separated(blocks: Iterable[list[str]]) -> Iterator[str]:
    for block in blocks:
        yield from block
        yield ""


_ESCAPES = str.maketrans({"\\": "\\\\", '"': '\\"', "\n": "\\n", "\t": "\\t"})


def _literal(value: str) -> str:
    return f'"{value.translate(_ESCAPES)}"'
