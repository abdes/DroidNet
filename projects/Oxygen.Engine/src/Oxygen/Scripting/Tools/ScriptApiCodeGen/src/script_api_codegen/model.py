# ===-----------------------------------------------------------------------===#
# Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
# copy at https://opensource.org/licenses/BSD-3-Clause.
# SPDX-License-Identifier: BSD-3-Clause
# ===-----------------------------------------------------------------------===#

"""What the declarations of the script API say, without anything of Clang."""

# pyright: strict

from __future__ import annotations

import re
from collections.abc import Sequence
from dataclasses import dataclass
from pathlib import Path


@dataclass(frozen=True, order=True)
class Position:
    """A place in a header."""

    path: Path
    line: int


@dataclass(frozen=True, order=True)
class Fault:
    """Why a declaration cannot be offered to scripts."""

    position: Position
    message: str

    def __str__(self) -> str:
        """The form that code editors and build logs turn into a link."""
        return f"{self.position.path}({self.position.line}): error: {self.message}"


class ApiError(Exception):
    """The API cannot be generated; holds every fault that was found."""

    def __init__(self, faults: Sequence[Fault]) -> None:
        super().__init__("\n".join(str(fault) for fault in faults))
        self.faults = tuple(faults)


@dataclass(frozen=True)
class Field:
    """A setting of a struct."""

    name: str
    type_name: str
    comment: str


@dataclass(frozen=True)
class Settings:
    """A struct whose fields a script writes as a table."""

    cpp_name: str
    fields: tuple[Field, ...]
    position: Position

    @property
    def name(self) -> str:
        """What the definitions call it."""
        return unqualified(self.cpp_name)


@dataclass(frozen=True)
class Word:
    """An enumerator, and the text that a script writes for it."""

    cpp_name: str

    @property
    def name(self) -> str:
        """`kRealtime` is `realtime`."""
        return snake_case(re.sub(r"^k(?=[A-Z0-9])", "", self.cpp_name))


@dataclass(frozen=True)
class Choice:
    """An enumeration, which is one of some words in a script."""

    cpp_name: str
    words: tuple[Word, ...]
    position: Position

    @property
    def name(self) -> str:
        """What the definitions call it."""
        return unqualified(self.cpp_name)


ScriptType = Settings | Choice


@dataclass(frozen=True)
class Parameter:
    """A parameter that a script gives; the permit is none of them."""

    name: str
    type_name: str


@dataclass(frozen=True)
class Function:
    """A function that scripts can call."""

    cpp_name: str
    parameters: tuple[Parameter, ...]
    result_type: str
    comment: str
    position: Position
    #: The handle that it belongs to, as C++ passes it: `const Light&`, with all
    #: namespaces. Empty for a function of an area.
    self_type: str = ""
    #: The name of this handle, such as `Light`.
    handle: str = ""
    #: What it is in Luau, when it takes `lua_State*` and C++ cannot tell.
    luau_type: str = ""
    #: The type and the operator that it is for, such as `Quat` and `__mul`.
    operator: tuple[str, str] | None = None
    #: Whether it sets a property that has nothing to read.
    is_write_only: bool = False

    @property
    def short_name(self) -> str:
        """Without the namespaces."""
        return unqualified(self.cpp_name)

    @property
    def full_name(self) -> str:
        """As a script writes it: `oxygen.math.quat`, `Light:set`, `Light.kind`."""
        if self.operator is not None:
            return ".".join(self.operator)
        if not self.self_type:
            return ".".join(filter(None, ("oxygen", area_of(self.cpp_name), self.name)))
        is_property = self.subject and self.name != "set"
        return f"{self.handle}{'.' if is_property else ':'}{self.name}"

    @property
    def subject(self) -> str:
        """`Range` of `GetRange` and `SetRange`, or nothing.

        Only of what can be a property: a method that asks for one thing, or is
        given one. What the scene can refuse has to answer, so it stays a method.
        """
        match = re.fullmatch(r"(Get|Set)([A-Z]\w*)", self.short_name)
        if match is None or not self.self_type:
            return ""
        can_be_refused = re.search(r"\b(Refusal|Failure)\b", self.result_type)
        if match[1] == "Set" and match[2] != SETTINGS and can_be_refused:
            return ""
        given = {"Get": 1, "Set": 2}[match[1]]
        return match[2] if len(self.parameters) == given else ""

    @property
    def is_setter(self) -> bool:
        """Whether it sets the subject, and does not ask for it."""
        return bool(self.subject) and self.short_name.startswith("Set")

    @property
    def name(self) -> str:
        """What a script calls it, or the property that it is for."""
        if self.is_setter and self.subject == SETTINGS:
            return "set"
        return snake_case(self.subject or self.short_name)


@dataclass(frozen=True)
class Method:
    """A function that a script calls, of an area or of a handle."""

    function: Function


@dataclass(frozen=True)
class Property:
    """What a script reads from a handle, and sets when there is a setter."""

    getter: Function
    setter: Function | None


@dataclass(frozen=True)
class WriteOnlyProperty:
    """What a script can only set."""

    setter: Function


@dataclass(frozen=True)
class SettingProperties:
    """A property for each setting, and the method `set` for several."""

    getter: Function
    setter: Function


@dataclass(frozen=True)
class Operator:
    """What Luau calls for an operator."""

    function: Function

    @property
    def operand(self) -> str:
        """The C++ type that has it."""
        if self.function.self_type:
            return self.function.self_type.removeprefix("const ").rstrip("& ")
        assert self.function.operator is not None
        return self.function.operator[0]


@dataclass(frozen=True)
class Constant:
    """A value in the table of an area."""

    cpp_name: str
    comment: str
    position: Position

    @property
    def name(self) -> str:
        """`kWorld` is `world`."""
        return snake_case(unqualified(self.cpp_name)[1:])


@dataclass(frozen=True)
class TypeAlias:
    """A type that only Luau can express."""

    cpp_name: str
    position: Position


Member = (
    Method
    | Property
    | WriteOnlyProperty
    | SettingProperties
    | Operator
    | Constant
    | TypeAlias
)

#: The subject that stands for all settings of a handle.
SETTINGS = "Settings"


def members(functions: Sequence[Function]) -> tuple[list[Member], list[Fault]]:
    """Joins the functions that are one thing for a script."""
    found: list[Member] = []
    faults: list[Fault] = []
    setters = {(f.handle, f.subject): f for f in functions if f.is_setter}
    getters = {
        (f.handle, f.subject) for f in functions if f.subject and not f.is_setter
    }
    for function in functions:
        if function.is_write_only:
            subject = (function.handle, function.subject)
            if not function.is_setter or subject in getters:
                faults.append(
                    Fault(
                        function.position,
                        f"'\\write_only' of '{function.short_name}' is for a setter "
                        "of a handle that has no getter",
                    )
                )
            else:
                found.append(WriteOnlyProperty(setters.pop(subject)))
                continue
        if function.is_setter:
            continue
        if function.operator is not None:
            found.append(Operator(function))  # it has no other name
            continue
        if not function.subject:
            found.append(Method(function))
            continue
        setter = setters.pop((function.handle, function.subject), None)
        if function.subject != SETTINGS:
            found.append(Property(function, setter))
        elif setter is not None:
            found.append(SettingProperties(function, setter))
        else:
            faults.append(
                Fault(
                    function.position,
                    f"'GetSettings' of {function.handle} has no 'SetSettings'. "
                    "Settings are for changing; give what is only read a name",
                )
            )
    faults += [
        Fault(
            setter.position,
            f"'{setter.short_name}' of {setter.handle} has no "
            f"'Get{setter.subject}'. What a script sets, it can also read, "
            "unless its comment has '\\write_only'",
        )
        for setter in setters.values()
    ]
    return found, faults


@dataclass(frozen=True)
class ApiHeader:
    """One header of the script API, and the types that it is the first to use."""

    path: Path
    functions: tuple[Function, ...]
    constants: tuple[Constant, ...]
    members: tuple[Member, ...]
    types: tuple[ScriptType, ...]
    #: Headers of the API whose generated names this one needs too.
    borrows_from: tuple[Path, ...]

    @property
    def name(self) -> str:
        """`Scene/Lights.h` is `SceneLights`."""
        return self.module + self.path.stem

    @property
    def module(self) -> str:
        """The folder of the header, such as `Scene`."""
        return self.path.parent.name

    @property
    def registration(self) -> str:
        """What the registry calls it: `lights`."""
        return snake_case(self.path.stem)

    @property
    def area(self) -> str:
        """The dotted path of its table below `oxygen`."""
        first = (*self.functions, *self.constants)[0]
        return area_of(first.cpp_name)


@dataclass(frozen=True)
class Api:
    """The whole script API, and the files that say what it is."""

    headers: tuple[ApiHeader, ...]
    sources: tuple[Path, ...]


#: The namespace of the script API. Each one inside it is a table of `oxygen`.
API_NAMESPACE = ("oxygen", "scripting", "api")


def unqualified(name: str) -> str:
    """The last part of a C++ name."""
    return name.rpartition("::")[2]


def area_of(cpp_name: str) -> str:
    """The namespaces of a function inside that of the API, with dots."""
    return ".".join(cpp_name.split("::")[len(API_NAMESPACE) : -1])


def snake_case(name: str) -> str:
    """`GetLocalPosition` is `get_local_position`, `AabbClamp` is `aabb_clamp`."""
    name = re.sub(r"([A-Z]+)([A-Z][a-z])", r"\1_\2", name)
    name = re.sub(r"([a-z0-9])([A-Z])", r"\1_\2", name)
    return name.lower()
