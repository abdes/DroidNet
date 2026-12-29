# ===-----------------------------------------------------------------------===#
# Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
# copy at https://opensource.org/licenses/BSD-3-Clause.
# SPDX-License-Identifier: BSD-3-Clause
# ===-----------------------------------------------------------------------===#

"""Reads the declarations of the script API with Clang.

This is the only module that knows Clang. It is imported when something has to
be read, so that a build without LLVM works as long as nothing has changed.
"""

# pyright: basic

from __future__ import annotations

import re
from collections.abc import Iterator, Sequence
from pathlib import Path

import clang.cindex as cx
from oxytools.libclang import load_clang

from . import comments, model
from .model import API_NAMESPACE, ApiError, Fault, Position

#: Types that belong to the API itself, such as permits and changes.
_PERMIT = "::".join((*API_NAMESPACE, "Permit"))

#: A constant of this type is a type for the definitions.
_LUAU_TYPE = "::".join((*API_NAMESPACE, "LuauType"))

#: How a header of the API leaves something out for scripts.
_VIEW = "ScriptView"
_HIDDEN = "kHidden"

#: The file that includes every header of the API. It exists only in memory.
_MAIN_FILE = "script_api_codegen_main.cpp"


def read(
    headers: Sequence[Path],
    source_root: Path,
    arguments: Sequence[str],
    libclang: str | None = None,
) -> model.Api:
    """Reads all headers as one file, or raises every fault that it found."""
    _, index = load_clang(libclang)
    ordered = sorted(header.resolve() for header in headers)
    main_file = source_root / _MAIN_FILE
    unit = index.parse(
        str(main_file),
        args=list(arguments),
        unsaved_files=[
            (str(main_file), "".join(f'#include "{h.as_posix()}"\n' for h in ordered))
        ],
        options=cx.TranslationUnit.PARSE_SKIP_FUNCTION_BODIES,
    )
    errors = [
        Fault(_position(d.location), d.spelling)
        for d in unit.diagnostics
        if d.severity >= cx.Diagnostic.Error
    ]
    if errors:
        raise ApiError(errors)
    assert unit.cursor is not None  # there is one when it could be parsed
    return _Reader(ordered, source_root.resolve()).read(unit.cursor)


class _Reader:
    def __init__(self, headers: Sequence[Path], source_root: Path) -> None:
        self._headers = headers
        self._source_root = source_root
        self._faults: list[Fault] = []
        self._types = _TypeReader(self._faults)

    def read(self, unit: cx.Cursor) -> model.Api:
        declared: dict[Path, list[cx.Cursor]] = {header: [] for header in self._headers}
        for cursor in _api_declarations(unit, ()):
            position = _position(cursor.location)
            hidden = _hidden_list(cursor)
            if position.path not in declared:
                if hidden is not None or _takes_permit(cursor):
                    self._fault(
                        position,
                        f"'{cursor.spelling}' is in a header that is not read. "
                        "Declare it in a header of one of the folders in Api",
                    )
            elif hidden is not None:
                self._hide(hidden)
            else:
                declared[position.path].append(cursor)

        # A type belongs to the first header that uses it, in the order of
        # their names. The others include the names of that one.
        owner: dict[str, Path] = {}
        result: list[model.ApiHeader] = []
        for header, cursors in declared.items():
            functions = [f for c in cursors if (f := self._function(c)) is not None]
            values = [v for c in cursors if (v := self._value(c)) is not None]
            constants = [v for v in values if isinstance(v, model.Constant)]
            used = self._types.take_used()
            own = [t for t in used if owner.setdefault(t.cpp_name, header) == header]
            if not functions and not constants:
                self._fault(Position(header, 1), "the header declares nothing")
                continue
            self._check_area([*functions, *constants])
            members, faults = model.members(functions)
            self._faults += faults
            result.append(
                model.ApiHeader(
                    path=header,
                    functions=tuple(functions),
                    constants=tuple(constants),
                    members=(*values, *members),
                    types=tuple(own),
                    borrows_from=tuple(
                        sorted({owner[t.cpp_name] for t in used} - {header})
                    ),
                )
            )
        self._check_names(result)
        if self._faults:
            raise ApiError(sorted(set(self._faults)))
        return model.Api(headers=tuple(result), sources=self._sources(result))

    def _hide(self, hidden: cx.Cursor) -> None:
        """Leaves out what a `ScriptView` hides, before any type is followed."""
        members = {
            _qualified(node.referenced)
            for node in hidden.walk_preorder()
            if node.kind == cx.CursorKind.DECL_REF_EXPR
            and node.referenced is not None
            and node.referenced.kind
            in (cx.CursorKind.FIELD_DECL, cx.CursorKind.ENUM_CONSTANT_DECL)
        }
        if not members:
            self._fault(
                _position(hidden.location),
                f"'{_HIDDEN}' names no field and no enumerator. Write them in it, "
                "such as `std::tuple { &Settings::range }`",
            )
        self._types.hidden |= members

    def _function(self, cursor: cx.Cursor) -> model.Function | None:
        """The function that a declaration offers, unless it is another thing."""
        position = _position(cursor.location)
        name = cursor.spelling.partition("<")[0]
        if cursor.kind == cx.CursorKind.FUNCTION_TEMPLATE:
            self._fault(
                position,
                f"'{name}' is a template. Declare a function for each type",
            )
            return None
        if cursor.kind != cx.CursorKind.FUNCTION_DECL:
            return None
        cpp_name = _qualified(cursor)
        documentation = comments.documentation(cursor.raw_comment)
        operator = self._operator(name, position, documentation)
        if _is_for_luau(cursor):
            return self._luau_function(cursor, documentation, operator)
        if "luau" in documentation.tags:
            self._fault(
                position,
                f"'{name}' has a '\\luau' type, and its declaration has one too. "
                "Only a function `(lua_State*) -> int` needs it",
            )

        parameters = [p for p in cursor.get_arguments() if p is not None]
        if not parameters or not _is_permit(parameters[0].type):
            self._fault(
                position,
                f"'{name}' does not say when it may be called. "
                "Its first parameter must be a permit, such as `const Asking&`",
            )
        for order, parameter in enumerate(parameters):
            self._check_parameter(name, order, parameter)
        self._check_comment(name, position, documentation.text)
        for given in parameters[1:]:
            self._types.follow(given.type)
        self._types.follow(cursor.result_type)
        is_method = len(parameters) > 1 and parameters[1].spelling == "self"
        return model.Function(
            cpp_name=cpp_name,
            self_type=parameters[1].type.get_canonical().spelling if is_method else "",
            handle=model.unqualified(_written_type(parameters[1].type))
            if is_method
            else "",
            operator=operator,
            parameters=tuple(
                model.Parameter(p.spelling, _written_type(p.type))
                for p in parameters[1:]
            ),
            result_type=_written_type(cursor.result_type),
            is_write_only="write_only" in documentation.tags,
            comment=documentation.text,
            position=position,
        )

    def _luau_function(
        self,
        cursor: cx.Cursor,
        documentation: comments.Documentation,
        operator: tuple[str, str] | None,
    ) -> model.Function:
        """A function that reads its arguments from Luau itself."""
        position = _position(cursor.location)
        if "luau" not in documentation.tags:
            self._fault(
                position,
                f"'{cursor.spelling}' takes lua_State*, so C++ does not say what "
                "scripts give it. Add its type to the comment, such as "
                "`\\luau (...any) -> ()`",
            )
        self._check_comment(cursor.spelling, position, documentation.text)
        return model.Function(
            cpp_name=_qualified(cursor),
            parameters=(),
            result_type="",
            comment=documentation.text,
            position=position,
            luau_type=documentation.tags.get("luau", ""),
            operator=operator,
        )

    def _value(self, cursor: cx.Cursor) -> model.Constant | model.TypeAlias | None:
        """The constant that a declaration offers, unless it is another thing."""
        if cursor.kind != cx.CursorKind.VAR_DECL:
            return None
        position = _position(cursor.location)
        name = cursor.spelling
        if _qualified(cursor.type.get_canonical().get_declaration()) == _LUAU_TYPE:
            return model.TypeAlias(_qualified(cursor), position)
        if not re.match(r"k[A-Z]", name) or not cursor.type.is_const_qualified():
            self._fault(
                position,
                f"'{name}' is no constant. Scripts get what is `inline constexpr`, "
                "with a name such as `kWorld`",
            )
        comment = comments.text(cursor.raw_comment)
        self._check_comment(name, position, comment)
        self._types.follow(cursor.type)
        return model.Constant(_qualified(cursor), comment, position)

    def _operator(
        self, name: str, position: Position, documentation: comments.Documentation
    ) -> tuple[str, str] | None:
        text = documentation.tags.get("operator")
        if text is None:
            return None
        match = re.fullmatch(r"(\w+)\.(__\w+)", text)
        if match is None:
            self._fault(
                position,
                f"'\\operator {text}' of '{name}' names no operator. Write the type "
                "and what Luau calls it, such as `\\operator Quat.__mul`",
            )
            return None
        return match[1], match[2]

    def _check_comment(self, name: str, position: Position, comment: str) -> None:
        if not comment:
            self._fault(
                position,
                f"'{name}' has no comment. It is the only help that the author "
                "of a script gets",
            )

    def _check_area(self, members: Sequence[model.Function | model.Constant]) -> None:
        area = model.area_of(members[0].cpp_name)
        for member in members:
            if (other := model.area_of(member.cpp_name)) != area:
                self._fault(
                    member.position,
                    f"'{model.unqualified(member.cpp_name)}' is in the area "
                    f"'{other}', and the members before it are in '{area}'. Give "
                    "each area a header",
                )

    def _check_parameter(self, function: str, order: int, cursor: cx.Cursor) -> None:
        position = _position(cursor.location)
        name = cursor.spelling
        if not name:
            self._fault(
                position,
                f"parameter {order + 1} of '{function}' has no name. "
                "Scripts are told about it by its name",
            )
        if name == "self" and order != 1:
            self._fault(
                position,
                f"'self' of '{function}' must come right after the permit",
            )
        if any(token.spelling == "=" for token in cursor.get_tokens()):
            self._fault(
                position,
                f"'{name}' of '{function}' has a default argument, which scripts "
                "cannot get. Make it a std::optional",
            )

    def _check_names(self, headers: Sequence[model.ApiHeader]) -> None:
        """Whatever has the same name for a script must be the same thing."""
        seen: dict[tuple[str, str], tuple[str, str]] = {}

        def claim(
            scope: str, name: str, who: str, position: Position, advice: str
        ) -> None:
            first = seen.setdefault((scope, name), (who, str(position)))
            if first != (who, str(position)):
                self._fault(
                    position,
                    f"'{who}' and '{first[0]}' are both '{name}' in a script. {advice}",
                )

        for header in headers:
            for member in header.members:
                match member:
                    case model.Method(function=function):
                        pass
                    case model.Property(getter=function):
                        pass
                    case model.WriteOnlyProperty(setter=function):
                        pass
                    case model.SettingProperties(setter=function):
                        pass
                    case model.Constant():
                        claim(
                            f"area {header.area}",
                            member.name,
                            model.unqualified(member.cpp_name),
                            member.position,
                            "Give them two names",
                        )
                        continue
                    case _:
                        continue
                # A handle has the same members in whatever area they are.
                claim(
                    f"handle {function.handle}"
                    if function.handle
                    else f"area {header.area}",
                    function.name,
                    function.short_name,
                    function.position,
                    "Give them two names",
                )
            for script_type in header.types:
                claim(
                    "types",
                    script_type.name,
                    script_type.cpp_name,
                    script_type.position,
                    "Rename one of them",
                )

    def _sources(self, headers: Sequence[model.ApiHeader]) -> tuple[Path, ...]:
        """Every file of the engine that says what the API is."""
        files = {header.path for header in headers}
        files.update(t.position.path for h in headers for t in h.types)
        return tuple(sorted(f for f in files if f.is_relative_to(self._source_root)))

    def _fault(self, position: Position, message: str) -> None:
        self._faults.append(Fault(position, message))


class _TypeReader:
    """Follows the types of functions to the settings and choices they name."""

    def __init__(self, faults: list[Fault]) -> None:
        self._faults = faults
        self._known: dict[str, model.ScriptType | None] = {}
        self._used: dict[str, model.ScriptType] = {}
        self._parts: dict[str, list[cx.Type]] = {}
        self._open: set[str] = set()
        #: Fields and enumerators that scripts do not see, with all namespaces.
        self.hidden: set[str] = set()

    def take_used(self) -> list[model.ScriptType]:
        """The types followed since the last call, each after those it holds."""
        used = list(self._used.values())
        self._used = {}
        return used

    def follow(self, type_: cx.Type) -> None:
        type_ = type_.get_canonical()
        if type_.kind in (cx.TypeKind.LVALUEREFERENCE, cx.TypeKind.RVALUEREFERENCE):
            type_ = type_.get_pointee().get_canonical()
        if type_.kind == cx.TypeKind.CONSTANTARRAY:
            self.follow(type_.element_type)
            return
        for order in range(max(0, type_.get_num_template_arguments())):
            argument = type_.get_template_argument_type(order)
            if argument.kind != cx.TypeKind.INVALID:
                self.follow(argument)

        declaration = type_.get_declaration()
        name = _qualified(declaration)
        if name in self._used or name in self._open or not _is_for_scripts(name):
            return
        if name not in self._known:
            self._known[name] = self._read(type_, declaration.get_definition(), name)
        script_type = self._known[name]
        if script_type is None:
            return
        self._open.add(name)  # a struct can lead back to itself
        for part in self._parts.get(name, ()):
            self.follow(part)
        self._open.remove(name)
        self._used[name] = script_type

    def _read(
        self, type_: cx.Type, definition: cx.Cursor | None, name: str
    ) -> model.ScriptType | None:
        if definition is None:
            return None
        if type_.kind == cx.TypeKind.ENUM:
            return self._choice(definition, name)
        if type_.kind == cx.TypeKind.RECORD and _holds_values_only(definition):
            return self._settings(type_, definition, name)
        return None

    def _choice(self, definition: cx.Cursor, name: str) -> model.Choice:
        words = tuple(
            model.Word(c.spelling)
            for c in definition.get_children()
            if c.kind == cx.CursorKind.ENUM_CONSTANT_DECL
            and _qualified(c) not in self.hidden
        )
        self._check_unique(
            definition, name, [(word.name, word.cpp_name) for word in words]
        )
        return model.Choice(name, words, _position(definition.location))

    def _settings(
        self, type_: cx.Type, definition: cx.Cursor, name: str
    ) -> model.Settings:
        fields = [f for f in type_.get_fields() if _qualified(f) not in self.hidden]
        self._parts[name] = [field.type for field in fields]
        return model.Settings(
            name,
            tuple(
                model.Field(
                    field.spelling,
                    _written_type(field.type),
                    comments.text(field.raw_comment),
                )
                for field in fields
            ),
            _position(definition.location),
        )

    def _check_unique(
        self, definition: cx.Cursor, owner: str, names: Sequence[tuple[str, str]]
    ) -> None:
        first: dict[str, str] = {}
        for name, cpp_name in names:
            if first.setdefault(name, cpp_name) != cpp_name:
                self._faults.append(
                    Fault(
                        _position(definition.location),
                        f"'{cpp_name}' and '{first[name]}' of {owner} are both "
                        f"'{name}' in a script. Rename one of them",
                    )
                )


def _api_declarations(scope: cx.Cursor, path: tuple[str, ...]) -> Iterator[cx.Cursor]:
    """What stands in the namespaces inside `oxygen::scripting::api`."""
    for cursor in scope.get_children():
        if cursor.kind == cx.CursorKind.NAMESPACE:
            inner = (*path, cursor.spelling)
            depth = min(len(inner), len(API_NAMESPACE))
            if inner[:depth] == API_NAMESPACE[:depth]:
                yield from _api_declarations(cursor, inner)
        elif len(path) >= len(API_NAMESPACE):
            yield cursor


def _is_for_scripts(name: str) -> bool:
    """Types of the engine, except those that the API is made of."""
    scope = tuple(name.split("::")[:-1])
    return scope[:1] == API_NAMESPACE[:1] and scope != API_NAMESPACE


def _holds_values_only(definition: cx.Cursor) -> bool:
    """Whether a struct is an aggregate: all is public, and nothing is hidden."""
    has_field = False
    for cursor in definition.get_children():
        if cursor.kind in (
            cx.CursorKind.CXX_BASE_SPECIFIER,
            cx.CursorKind.CONSTRUCTOR,
        ):
            return False
        if cursor.kind == cx.CursorKind.FIELD_DECL:
            if cursor.access_specifier != cx.AccessSpecifier.PUBLIC:
                return False
            has_field = True
    return has_field


def _hidden_list(cursor: cx.Cursor) -> cx.Cursor | None:
    """The list of what scripts do not see, if this is a view that has one."""
    if cursor.kind != cx.CursorKind.STRUCT_DECL or cursor.spelling != _VIEW:
        return None
    return next((c for c in cursor.get_children() if c.spelling == _HIDDEN), None)


def _is_for_luau(cursor: cx.Cursor) -> bool:
    """Whether Luau calls it as it is: `(lua_State*) -> int`."""
    return cursor.type.get_canonical().spelling == "int (lua_State *)"


def _takes_permit(cursor: cx.Cursor) -> bool:
    """Whether it is a function of the API, wherever it stands."""
    if cursor.kind != cx.CursorKind.FUNCTION_DECL:
        return False
    first = next(iter(cursor.get_arguments()), None)
    return first is not None and _is_permit(first.type)


def _is_permit(type_: cx.Type) -> bool:
    if type_.kind != cx.TypeKind.LVALUEREFERENCE:
        return False
    pointee = type_.get_pointee()
    declaration = pointee.get_canonical().get_declaration()
    return pointee.is_const_qualified() and _qualified(declaration) == _PERMIT


def _written_type(type_: cx.Type) -> str:
    """The type as the header has it, without `const` and the reference."""
    if type_.kind == cx.TypeKind.LVALUEREFERENCE:
        type_ = type_.get_pointee()
    return type_.spelling.removeprefix("const ")


def _qualified(cursor: cx.Cursor | None) -> str:
    parts: list[str] = []
    while (
        cursor is not None
        and not cursor.kind.is_invalid()
        and cursor.kind != cx.CursorKind.TRANSLATION_UNIT
    ):
        if cursor.spelling and not cursor.is_anonymous():
            parts.append(cursor.spelling)
        cursor = cursor.semantic_parent
    return "::".join(reversed(parts))


def _position(location: cx.SourceLocation) -> Position:
    if location.file is None:
        return Position(Path(_MAIN_FILE), 0)
    return Position(Path(location.file.name).resolve(), location.line)
